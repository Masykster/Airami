"""PlatformIO pre-build script that generates an ESP-IDF / Arduino-ESP32 binary
x509_crt_bundle from the host's Mozilla/OS root CA store (certifi or system PEM).

Zero certificates are hardcoded or checked into git: the binary bundle is generated
into .pio/x509_crt_bundle at build time and linked directly into Flash (DROM) via
`board_build.embed_files`, then attached with `WiFiClientSecure::setCACertBundle()`.

Binary layout matches Arduino-ESP32's `libraries/WiFiClientSecure/src/esp_crt_bundle.c`:
  uint16_be num_certs
  repeated num_certs times (sorted lexicographically by subject_der):
    uint16_be len(subject_der)
    uint16_be len(spki_der)
    bytes     subject_der   (raw DER Name)
    bytes     spki_der      (raw DER SubjectPublicKeyInfo)
"""

from __future__ import annotations

import base64
import os
import re
import struct
import sys
from pathlib import Path

PEM_RE = re.compile(
    r"-----BEGIN CERTIFICATE-----\s*([A-Za-z0-9+/=\s]+?)\s*-----END CERTIFICATE-----"
)


def _read_tlv(data: bytes, offset: int) -> tuple[int, int, int, int]:
    """Parse one DER TLV at `offset`. Returns (tag, content_start, content_end, next_offset)."""
    if offset >= len(data):
        raise ValueError("Unexpected end of DER data")
    tag = data[offset]
    pos = offset + 1
    if pos >= len(data):
        raise ValueError("Truncated DER length")
    first = data[pos]
    pos += 1
    if first < 0x80:
        length = first
    else:
        num_bytes = first & 0x7F
        if num_bytes == 0 or pos + num_bytes > len(data):
            raise ValueError("Indefinite or truncated DER length")
        length = int.from_bytes(data[pos : pos + num_bytes], "big")
        pos += num_bytes
    end = pos + length
    if end > len(data):
        raise ValueError("DER value exceeds buffer")
    return tag, pos, end, end


def extract_subject_and_spki(cert_der: bytes) -> tuple[bytes, bytes]:
    """Extract exact raw DER (subject, subjectPublicKeyInfo) from an X.509 DER certificate."""
    # Certificate ::= SEQUENCE { tbsCertificate, signatureAlgorithm, signatureValue }
    tag, tbs_outer_start, _, _ = _read_tlv(cert_der, 0)
    if tag != 0x30:
        raise ValueError("Certificate is not a SEQUENCE")

    # tbsCertificate ::= SEQUENCE { [0] version OPTIONAL, serialNumber, signature,
    #                               issuer, validity, subject, subjectPublicKeyInfo, ... }
    tag, pos, tbs_end, _ = _read_tlv(cert_der, tbs_outer_start)
    if tag != 0x30:
        raise ValueError("TBSCertificate is not a SEQUENCE")

    # Field 0: optional explicit [0] version
    if pos < tbs_end and cert_der[pos] == 0xA0:
        _, _, _, pos = _read_tlv(cert_der, pos)

    # Skip serialNumber, signature, issuer, validity (4 fields)
    for _ in range(4):
        _, _, _, pos = _read_tlv(cert_der, pos)

    # Field 5: subject (raw DER TLV)
    subj_start = pos
    subj_tag, _, _, pos = _read_tlv(cert_der, pos)
    if subj_tag != 0x30:
        raise ValueError("Subject is not a SEQUENCE")
    subject_der = cert_der[subj_start:pos]

    # Field 6: subjectPublicKeyInfo (raw DER TLV)
    spki_start = pos
    spki_tag, _, _, pos = _read_tlv(cert_der, pos)
    if spki_tag != 0x30:
        raise ValueError("SubjectPublicKeyInfo is not a SEQUENCE")
    spki_der = cert_der[spki_start:pos]

    return subject_der, spki_der


def _count_pem_certs(path: Path) -> int:
    try:
        return len(PEM_RE.findall(path.read_text(encoding="utf-8", errors="ignore")))
    except OSError:
        return 0


def find_ca_pem(project_dir: Path | None = None) -> Path:
    """Locate Mozilla/OS root CA bundle PEM on the build host."""
    env_override = os.environ.get("AIRAMI_CA_BUNDLE_PEM")
    if env_override:
        p = Path(env_override)
        if p.is_file():
            return p

    candidates: list[Path] = []
    try:
        import certifi  # type: ignore

        candidates.append(Path(certifi.where()))
    except Exception:
        pass

    for path_str in (
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/cert.pem",
        "/etc/ssl/ca-bundle.pem",
    ):
        candidates.append(Path(path_str))

    repo_root = project_dir.parent if project_dir else Path(__file__).resolve().parents[2]
    candidates.extend(sorted(repo_root.glob("airami-dashboard/.venv/lib/python*/site-packages/certifi/cacert.pem")))

    # Require >= 20 root CAs to avoid accidentally embedding a 1-cert stub bundle.
    for p in candidates:
        if p.is_file() and _count_pem_certs(p) >= 20:
            return p

    raise FileNotFoundError(
        "Could not locate a full Mozilla/system root CA bundle PEM (>= 20 certs). "
        "Install Python 'certifi' or set AIRAMI_CA_BUNDLE_PEM."
    )


def build_bundle(pem_path: Path, output_path: Path) -> tuple[int, int]:
    pem_text = pem_path.read_text(encoding="utf-8", errors="ignore")
    entries: dict[bytes, bytes] = {}
    for match in PEM_RE.finditer(pem_text):
        try:
            der = base64.b64decode(match.group(1))
            subject_der, spki_der = extract_subject_and_spki(der)
        except Exception:
            continue
        if len(subject_der) > 0xFFFF or len(spki_der) > 0xFFFF:
            continue
        entries[subject_der] = spki_der

    if not entries:
        raise RuntimeError(f"No valid X.509 certificates parsed from {pem_path}")

    sorted_items = sorted(entries.items(), key=lambda kv: kv[0])
    chunks = [struct.pack(">H", len(sorted_items))]
    for subject_der, spki_der in sorted_items:
        chunks.append(struct.pack(">HH", len(subject_der), len(spki_der)))
        chunks.append(subject_der)
        chunks.append(spki_der)
    blob = b"".join(chunks)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    if not output_path.exists() or output_path.read_bytes() != blob:
        output_path.write_bytes(blob)
    return len(sorted_items), len(blob)


def _pio_entry() -> None:
    try:
        Import("env")  # type: ignore  # noqa: F821
    except NameError:
        return
    project_dir = Path(env["PROJECT_DIR"])  # type: ignore  # noqa: F821
    out_file = project_dir / ".pio" / "x509_crt_bundle"
    pem_path = find_ca_pem(project_dir)
    count, size = build_bundle(pem_path, out_file)
    print(f"[crt-bundle] Embedded {count} Mozilla/system root CAs ({size} B) from {pem_path}")


if __name__ == "__main__":
    pem = find_ca_pem()
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(".pio/x509_crt_bundle")
    n, sz = build_bundle(pem, out)
    print(f"Wrote {out} ({n} root CAs, {sz} bytes) from {pem}")
else:
    _pio_entry()
