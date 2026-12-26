/* Zero-dependency WebGL2 3D product viewer for the Airami v16 enclosure. */
(() => {
  const LED_COLORS = {
    AMAN: [0.04, 0.67, 0.14],
    BERESIKO: [0.98, 0.70, 0.08],
    BAHAYA: [0.86, 0.24, 0.24],
  };

  function showFallbackImage(loadingEl, baseUrl) {
    if (!loadingEl) return;
    loadingEl.textContent = "";
    const img = document.createElement("img");
    img.src = baseUrl + "app/static/model/v16_print_reference.png";
    img.alt = "Airami v16 enclosure";
    img.style.maxWidth = "94%";
    img.style.maxHeight = "92%";
    img.style.objectFit = "contain";
    img.style.borderRadius = "10px";
    loadingEl.appendChild(img);
  }

  function initViewer(wrap) {
    if (!wrap || wrap.getAttribute("data-airami-init") === "1") return;
    wrap.setAttribute("data-airami-init", "1");

    const id = wrap.getAttribute("data-airami-3d");
    const litLabel = wrap.getAttribute("data-lit") || "AMAN";
    const canvas = document.getElementById(id + "-canvas");
    const loadingEl = document.getElementById(id + "-loading");
    const controlsEl = document.getElementById(id + "-controls");
    if (!canvas) return;

    const baseUrl = window.location.origin + "/";

    const gl =
      canvas.getContext("webgl2", { antialias: true, alpha: true, powerPreference: "high-performance" }) ||
      canvas.getContext("webgl", { antialias: true, alpha: true });

    if (!gl) {
      showFallbackImage(loadingEl, baseUrl);
      return;
    }

    const vsSrc = [
      "attribute vec3 aPos;",
      "attribute vec3 aNorm;",
      "uniform mat4 uMVP;",
      "uniform mat4 uModel;",
      "varying vec3 vNorm;",
      "varying vec3 vWorld;",
      "void main() {",
      "  vec4 w = uModel * vec4(aPos, 1.0);",
      "  vWorld = w.xyz;",
      "  vNorm = normalize(mat3(uModel) * aNorm);",
      "  gl_Position = uMVP * w;",
      "}",
    ].join("\n");

    const fsSrc = [
      "precision highp float;",
      "varying vec3 vNorm;",
      "varying vec3 vWorld;",
      "uniform vec3 uColor;",
      "uniform vec3 uEmissive;",
      "uniform float uSpec;",
      "uniform float uShininess;",
      "uniform float uAlpha;",
      "uniform vec3 uCamPos;",
      "void main() {",
      "  vec3 N = normalize(gl_FrontFacing ? vNorm : -vNorm);",
      "  vec3 V = normalize(uCamPos - vWorld);",
      "  // Key (top-front-right), warm-neutral fill (front-left), crisp studio rim (back-top)",
      "  vec3 L1 = normalize(vec3(0.55, 0.85, 0.72));",
      "  vec3 L2 = normalize(vec3(-0.82, 0.35, 0.62));",
      "  vec3 L3 = normalize(vec3(-0.15, 0.55, -0.88));",
      "  float d1 = max(dot(N, L1), 0.0);",
      "  float d2 = max(dot(N, L2), 0.0);",
      "  float d3 = max(dot(N, L3), 0.0);",
      "  vec3 hemi = mix(vec3(0.32, 0.35, 0.40), vec3(0.74, 0.78, 0.85), N.y * 0.5 + 0.5);",
      "  float ao = clamp(0.84 + 0.16 * clamp((vWorld.y + 28.0) / 52.0, 0.0, 1.0), 0.82, 1.0);",
      "  vec3 H1 = normalize(L1 + V);",
      "  vec3 H2 = normalize(L2 + V);",
      "  float spec = pow(max(dot(N, H1), 0.0), uShininess) * uSpec",
      "             + pow(max(dot(N, H2), 0.0), uShininess * 0.7) * (uSpec * 0.38);",
      "  float fresnel = pow(1.0 - max(dot(N, V), 0.0), 2.4);",
      "  vec3 rimCol = vec3(0.78, 0.86, 1.0) * fresnel * (0.28 + 0.35 * uSpec);",
      "  vec3 diffuse = uColor * (hemi * 0.66 + d1 * 0.72 + d2 * 0.36 + d3 * 0.24) * ao;",
      "  vec3 col = diffuse + vec3(spec) + rimCol + uEmissive;",
      "  gl_FragColor = vec4(col, uAlpha);",
      "}",
    ].join("\n");

    function compile(type, src) {
      const s = gl.createShader(type);
      gl.shaderSource(s, src);
      gl.compileShader(s);
      return s;
    }

    const prog = gl.createProgram();
    gl.attachShader(prog, compile(gl.VERTEX_SHADER, vsSrc));
    gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, fsSrc));
    gl.linkProgram(prog);
    gl.useProgram(prog);

    const loc = {
      aPos: gl.getAttribLocation(prog, "aPos"),
      aNorm: gl.getAttribLocation(prog, "aNorm"),
      uMVP: gl.getUniformLocation(prog, "uMVP"),
      uModel: gl.getUniformLocation(prog, "uModel"),
      uColor: gl.getUniformLocation(prog, "uColor"),
      uEmissive: gl.getUniformLocation(prog, "uEmissive"),
      uSpec: gl.getUniformLocation(prog, "uSpec"),
      uShininess: gl.getUniformLocation(prog, "uShininess"),
      uAlpha: gl.getUniformLocation(prog, "uAlpha"),
      uCamPos: gl.getUniformLocation(prog, "uCamPos"),
    };

    function mat4Mul(a, b) {
      const o = new Float32Array(16);
      for (let c = 0; c < 4; c++) {
        for (let r = 0; r < 4; r++) {
          o[c * 4 + r] =
            a[0 * 4 + r] * b[c * 4 + 0] +
            a[1 * 4 + r] * b[c * 4 + 1] +
            a[2 * 4 + r] * b[c * 4 + 2] +
            a[3 * 4 + r] * b[c * 4 + 3];
        }
      }
      return o;
    }

    function mat4Perspective(fovRad, aspect, near, far) {
      const f = 1.0 / Math.tan(fovRad / 2);
      const nf = 1 / (near - far);
      return new Float32Array([
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (far + near) * nf, -1,
        0, 0, 2 * far * near * nf, 0,
      ]);
    }

    function mat4LookAt(eye, target, up) {
      let zx = eye[0] - target[0], zy = eye[1] - target[1], zz = eye[2] - target[2];
      const zl = Math.hypot(zx, zy, zz) || 1;
      zx /= zl; zy /= zl; zz /= zl;
      let xx = up[1] * zz - up[2] * zy;
      let xy = up[2] * zx - up[0] * zz;
      let xz = up[0] * zy - up[1] * zx;
      const xl = Math.hypot(xx, xy, xz) || 1;
      xx /= xl; xy /= xl; xz /= xl;
      const yx = zy * xz - zz * xy;
      const yy = zz * xx - zx * xz;
      const yz = zx * xy - zy * xx;
      return new Float32Array([
        xx, yx, zx, 0,
        xy, yy, zy, 0,
        xz, yz, zz, 0,
        -(xx * eye[0] + xy * eye[1] + xz * eye[2]),
        -(yx * eye[0] + yy * eye[1] + yz * eye[2]),
        -(zx * eye[0] + zy * eye[1] + zz * eye[2]),
        1,
      ]);
    }

    function mat4Translate(x, y, z) {
      return new Float32Array([
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        x, y, z, 1,
      ]);
    }

    function createMesh(pos, norm) {
      const pBuf = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, pBuf);
      gl.bufferData(gl.ARRAY_BUFFER, pos, gl.STATIC_DRAW);
      const nBuf = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, nBuf);
      gl.bufferData(gl.ARRAY_BUFFER, norm, gl.STATIC_DRAW);
      return { pBuf, nBuf, count: pos.length / 3 };
    }

    function parseBinarySTL(buf, flipLid) {
      const dv = new DataView(buf);
      const n = dv.getUint32(80, true);
      if (84 + n * 50 !== buf.byteLength) {
        throw new Error("Invalid binary STL size");
      }
      const pos = new Float32Array(n * 9);
      const norm = new Float32Array(n * 9);
      for (let i = 0; i < n; i++) {
        const off = 84 + i * 50;
        const v = [];
        for (let k = 0; k < 3; k++) {
          let x = dv.getFloat32(off + 12 + k * 12, true);
          let y = dv.getFloat32(off + 16 + k * 12, true);
          let z = dv.getFloat32(off + 20 + k * 12, true);
          if (flipLid) {
            y = -y;
            z = 47.0 - z;
          }
          v.push([x, z - 23.5, -y]);
        }
        const e1x = v[1][0] - v[0][0], e1y = v[1][1] - v[0][1], e1z = v[1][2] - v[0][2];
        const e2x = v[2][0] - v[0][0], e2y = v[2][1] - v[0][1], e2z = v[2][2] - v[0][2];
        let nx = e1y * e2z - e1z * e2y;
        let ny = e1z * e2x - e1x * e2z;
        let nz = e1x * e2y - e1y * e2x;
        const nl = Math.hypot(nx, ny, nz) || 1;
        nx /= nl; ny /= nl; nz /= nl;
        for (let k = 0; k < 3; k++) {
          const idx = i * 9 + k * 3;
          pos[idx] = v[k][0]; pos[idx + 1] = v[k][1]; pos[idx + 2] = v[k][2];
          norm[idx] = nx; norm[idx + 1] = ny; norm[idx + 2] = nz;
        }
      }
      return createMesh(pos, norm);
    }

    function makeSphere(cx, cy, cz, r, seg = 12) {
      const pos = [], norm = [];
      for (let i = 0; i < seg; i++) {
        const t0 = (i / seg) * Math.PI, t1 = ((i + 1) / seg) * Math.PI;
        for (let j = 0; j < seg * 2; j++) {
          const p0 = (j / (seg * 2)) * Math.PI * 2, p1 = ((j + 1) / (seg * 2)) * Math.PI * 2;
          const pts = [
            [Math.sin(t0) * Math.cos(p0), Math.cos(t0), Math.sin(t0) * Math.sin(p0)],
            [Math.sin(t1) * Math.cos(p0), Math.cos(t1), Math.sin(t1) * Math.sin(p0)],
            [Math.sin(t1) * Math.cos(p1), Math.cos(t1), Math.sin(t1) * Math.sin(p1)],
            [Math.sin(t0) * Math.cos(p1), Math.cos(t0), Math.sin(t0) * Math.sin(p1)],
          ];
          for (const tri of [[0, 1, 2], [0, 2, 3]]) {
            for (const k of tri) {
              const p = pts[k];
              pos.push(cx + p[0] * r, cy + p[1] * r, cz + p[2] * r);
              norm.push(p[0], p[1], p[2]);
            }
          }
        }
      }
      return createMesh(new Float32Array(pos), new Float32Array(norm));
    }

    function makeBox(x0, x1, y0, y1, z0, z1) {
      const faces = [
        [[x0,y1,z0],[x0,y1,z1],[x1,y1,z1],[x1,y1,z0],[0,1,0]],
        [[x0,y0,z0],[x1,y0,z0],[x1,y0,z1],[x0,y0,z1],[0,-1,0]],
        [[x0,y0,z1],[x1,y0,z1],[x1,y1,z1],[x0,y1,z1],[0,0,1]],
        [[x0,y0,z0],[x0,y1,z0],[x1,y1,z0],[x1,y0,z0],[0,0,-1]],
        [[x1,y0,z0],[x1,y1,z0],[x1,y1,z1],[x1,y0,z1],[1,0,0]],
        [[x0,y0,z0],[x0,y0,z1],[x0,y1,z1],[x0,y1,z0],[-1,0,0]],
      ];
      const pos = [], norm = [];
      for (const f of faces) {
        for (const idx of [0, 1, 2, 0, 2, 3]) {
          pos.push(...f[idx]);
          norm.push(...f[4]);
        }
      }
      return createMesh(new Float32Array(pos), new Float32Array(norm));
    }

    const oledMesh = makeBox(-12.2, 19.6, 18.8, 20.6, -19.2, -2.8);
    const ledSpecs = [
      { label: "AMAN",     mesh: makeSphere(-8.3, 22.8, -30.0, 2.35), col: LED_COLORS.AMAN },
      { label: "BERESIKO", mesh: makeSphere( 3.7, 22.8, -30.0, 2.35), col: LED_COLORS.BERESIKO },
      { label: "BAHAYA",   mesh: makeSphere(15.7, 22.8, -30.0, 2.35), col: LED_COLORS.BAHAYA },
    ];

    const parts = [];
    async function loadStl(file) {
      const res = await fetch(baseUrl + "app/static/model/" + file);
      if (!res.ok) throw new Error("HTTP " + res.status + " for " + file);
      return res.arrayBuffer();
    }

    Promise.all([
      loadStl("v16_body_dark.stl"),
      loadStl("v16_lid_white.stl"),
      loadStl("v16_lid_strip_blue.stl"),
      loadStl("v16_door_rod_blue.stl"),
    ])
      .then(([bodyBuf, lidBuf, stripBuf, doorBuf]) => {
        parts.push({
          name: "body",
          mesh: parseBinarySTL(bodyBuf, false),
          color: [0.22, 0.25, 0.31],
          spec: 0.42, shininess: 24,
          yAssembled: 0, yExploded: -16,
        });
        parts.push({
          name: "lid",
          mesh: parseBinarySTL(lidBuf, true),
          color: [0.94, 0.95, 0.97],
          spec: 0.32, shininess: 42,
          yAssembled: 0, yExploded: 28,
        });
        parts.push({
          name: "strip",
          mesh: parseBinarySTL(stripBuf, true),
          color: [0.18, 0.43, 0.92],
          spec: 0.52, shininess: 52,
          yAssembled: 0, yExploded: 40,
        });
        parts.push({
          name: "door",
          mesh: parseBinarySTL(doorBuf, false),
          color: [0.18, 0.43, 0.92],
          spec: 0.52, shininess: 52,
          yAssembled: 0, yExploded: 20,
          onlyExploded: true,
        });
        if (loadingEl) loadingEl.style.display = "none";
      })
      .catch(() => {
        showFallbackImage(loadingEl, baseUrl);
      });

    let yaw = -0.52, pitch = 0.54, dist = 215;
    let targetYaw = yaw, targetPitch = pitch, targetDist = dist;
    let explode = 0, targetExplode = 0;
    let autoSpin = true;
    let dragging = false, lastX = 0, lastY = 0;

    const PRESETS = {
      assembled: { yaw: -0.52, pitch: 0.54, dist: 215, explode: 0, spin: true },
      exploded:  { yaw: -0.60, pitch: 0.42, dist: 258, explode: 1, spin: true },
      top:       { yaw:  0.00, pitch: 1.46, dist: 205, explode: 0, spin: false },
      under:     { yaw:  0.12, pitch: -1.36, dist: 210, explode: 0, spin: false },
    };

    if (controlsEl) {
      controlsEl.querySelectorAll("button").forEach(btn => {
        btn.addEventListener("click", () => {
          const p = PRESETS[btn.dataset.mode];
          if (!p) return;
          targetYaw = p.yaw; targetPitch = p.pitch; targetDist = p.dist;
          targetExplode = p.explode; autoSpin = p.spin;
          controlsEl.querySelectorAll("button").forEach(b => b.classList.toggle("is-active", b === btn));
        });
      });
    }

    canvas.addEventListener("pointerdown", e => {
      dragging = true; autoSpin = false;
      lastX = e.clientX; lastY = e.clientY;
      canvas.style.cursor = "grabbing";
      canvas.setPointerCapture(e.pointerId);
    });
    canvas.addEventListener("pointermove", e => {
      if (!dragging) return;
      const dx = e.clientX - lastX, dy = e.clientY - lastY;
      lastX = e.clientX; lastY = e.clientY;
      targetYaw -= dx * 0.009;
      targetPitch = Math.max(-1.48, Math.min(1.48, targetPitch + dy * 0.009));
    });
    canvas.addEventListener("pointerup", () => { dragging = false; canvas.style.cursor = "grab"; });
    canvas.addEventListener("pointercancel", () => { dragging = false; canvas.style.cursor = "grab"; });
    canvas.addEventListener("wheel", e => {
      e.preventDefault();
      targetDist = Math.max(135, Math.min(340, targetDist + e.deltaY * 0.16));
    }, { passive: false });

    function resize() {
      const dpr = Math.min(window.devicePixelRatio || 1, 2);
      const w = Math.max(1, Math.floor(wrap.clientWidth * dpr));
      const h = Math.max(1, Math.floor(wrap.clientHeight * dpr));
      if (canvas.width !== w || canvas.height !== h) {
        canvas.width = w; canvas.height = h;
      }
    }
    resize();
    const ro = new ResizeObserver(resize);
    ro.observe(wrap);

    function drawMesh(mesh, modelMat, vpMat, color, emissive, spec, shininess, alpha) {
      const mvp = mat4Mul(vpMat, modelMat);
      gl.uniformMatrix4fv(loc.uMVP, false, mvp);
      gl.uniformMatrix4fv(loc.uModel, false, modelMat);
      gl.uniform3fv(loc.uColor, color);
      gl.uniform3fv(loc.uEmissive, emissive);
      gl.uniform1f(loc.uSpec, spec);
      gl.uniform1f(loc.uShininess, shininess);
      gl.uniform1f(loc.uAlpha, alpha);

      gl.bindBuffer(gl.ARRAY_BUFFER, mesh.pBuf);
      gl.enableVertexAttribArray(loc.aPos);
      gl.vertexAttribPointer(loc.aPos, 3, gl.FLOAT, false, 0, 0);

      gl.bindBuffer(gl.ARRAY_BUFFER, mesh.nBuf);
      gl.enableVertexAttribArray(loc.aNorm);
      gl.vertexAttribPointer(loc.aNorm, 3, gl.FLOAT, false, 0, 0);

      gl.drawArrays(gl.TRIANGLES, 0, mesh.count);
    }

    let rafId = 0;
    function frame() {
      if (!document.body.contains(canvas)) {
        ro.disconnect();
        cancelAnimationFrame(rafId);
        return;
      }
      if (autoSpin) targetYaw += 0.0032;
      yaw += (targetYaw - yaw) * 0.10;
      pitch += (targetPitch - pitch) * 0.10;
      dist += (targetDist - dist) * 0.10;
      explode += (targetExplode - explode) * 0.09;

      gl.viewport(0, 0, canvas.width, canvas.height);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      gl.enable(gl.DEPTH_TEST);
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);

      const aspect = canvas.width / Math.max(1, canvas.height);
      const proj = mat4Perspective((33 * Math.PI) / 180, aspect, 5, 1200);
      const eye = [
        dist * Math.cos(pitch) * Math.sin(yaw),
        dist * Math.sin(pitch),
        dist * Math.cos(pitch) * Math.cos(yaw),
      ];
      const view = mat4LookAt(eye, [0, explode * 6, 0], [0, 1, 0]);
      const vp = mat4Mul(proj, view);
      gl.uniform3fv(loc.uCamPos, eye);

      for (const p of parts) {
        if (p.onlyExploded && explode < 0.04) continue;
        const dy = p.yAssembled + (p.yExploded - p.yAssembled) * explode;
        const alpha = p.onlyExploded ? Math.min(1, explode * 1.4) : 1.0;
        const tx = p.onlyExploded ? 26 * explode : 0;
        const tz = p.onlyExploded ? 18 * explode : 0;
        drawMesh(p.mesh, mat4Translate(tx, dy, tz), vp, p.color, [0, 0, 0], p.spec, p.shininess, alpha);
      }

      const lidDy = 28 * explode;
      drawMesh(oledMesh, mat4Translate(0, lidDy, 0), vp, [0.05, 0.07, 0.10], [0.02, 0.05, 0.11], 0.65, 64, 1.0);
      for (const led of ledSpecs) {
        const isLit = led.label === litLabel;
        const col = isLit ? led.col : [led.col[0] * 0.28, led.col[1] * 0.28, led.col[2] * 0.28];
        const em = isLit ? [led.col[0] * 0.65, led.col[1] * 0.65, led.col[2] * 0.65] : [0, 0, 0];
        drawMesh(led.mesh, mat4Translate(0, lidDy, 0), vp, col, em, 0.7, 72, 1.0);
      }

      rafId = requestAnimationFrame(frame);
    }
    rafId = requestAnimationFrame(frame);
  }

  document.querySelectorAll("[data-airami-3d]").forEach(initViewer);
})();
