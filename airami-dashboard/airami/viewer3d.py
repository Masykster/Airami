"""Zero-dependency WebGL2 3D product viewer for the Airami v16 enclosure STL files.

Renders the real 3D-printed parts served from static/model/ via static/model/viewer3d.js
(external script avoids DOMPurify inline-script sanitization and allows browser caching):
  - v16_body_dark.stl      (dark graphite body, 130 x 90 x 44 mm)
  - v16_lid_white.stl      (white top lid, flipped to sit at Z = 47 mm)
  - v16_lid_strip_blue.stl (cobalt accent strip in lid front groove)
  - v16_door_rod_blue.stl  (curved servo vent door + link rod, shown in Exploded view)
"""

from airami.config import LABELS


def render_viewer_html(
    *,
    active_label: str | None = "AMAN",
    height: int = 440,
    viewer_id: str = "airami3d",
) -> str:
    """Return HTML + CSS + external script tag for the interactive 3D Airami enclosure."""
    safe_id = "".join(ch for ch in viewer_id if ch.isalnum() or ch in "_-") or "airami3d"
    lit_label = active_label if active_label in LABELS else "AMAN"

    return f"""
<div id="{safe_id}-wrap" data-airami-3d="{safe_id}" data-lit="{lit_label}"
  style="position:relative;width:100%;height:{height}px;border-radius:16px;
  border:1px solid color-mix(in srgb, currentColor 20%, transparent);
  background:
    radial-gradient(ellipse 68% 58% at 50% 46%, #e7edf6 0%, #cdd7e6 58%, #b3c0d4 100%);
  color:#141821;
  box-shadow:inset 0 1px 0 rgba(255,255,255,0.65), 0 12px 32px rgba(0,0,0,0.16);
  overflow:hidden;user-select:none;-webkit-user-select:none;touch-action:none;">

  <canvas id="{safe_id}-canvas" style="width:100%;height:100%;display:block;cursor:grab;
    filter:drop-shadow(0 18px 20px rgba(15,23,42,0.28));"></canvas>

  <div id="{safe_id}-loading" style="position:absolute;inset:0;display:flex;align-items:center;justify-content:center;
    font-family:IBM Plex Mono,ui-monospace,monospace;font-size:12px;color:#141821;opacity:0.7;pointer-events:none;">
    Loading 3D enclosure…
  </div>

  <div style="position:absolute;bottom:14px;left:14px;right:14px;display:flex;
    justify-content:center;align-items:center;pointer-events:none;">
    <div id="{safe_id}-controls" style="display:inline-flex;gap:6px;padding:4px;border-radius:10px;
      border:1px solid rgba(20,24,33,0.12);
      background:rgba(255,255,255,0.78);color:#141821;backdrop-filter:blur(8px);pointer-events:auto;">
      <button type="button" data-mode="assembled" class="{safe_id}-btn is-active">Assembled</button>
      <button type="button" data-mode="exploded" class="{safe_id}-btn">Exploded</button>
      <button type="button" data-mode="top" class="{safe_id}-btn">Top Lid</button>
      <button type="button" data-mode="under" class="{safe_id}-btn">Underside</button>
    </div>
  </div>
</div>

<style>
  .{safe_id}-btn {{
    appearance:none;border:none;background:transparent;color:inherit;
    font-family:IBM Plex Sans,system-ui,sans-serif;font-size:12px;font-weight:500;
    padding:5px 11px;border-radius:7px;cursor:pointer;opacity:0.74;
    transition:background 0.15s ease, opacity 0.15s ease, color 0.15s ease;
  }}
  .{safe_id}-btn:hover {{
    opacity:1;
    background:color-mix(in srgb, currentColor 9%, transparent);
  }}
  .{safe_id}-btn.is-active {{
    opacity:1;
    background:#2b63d9;
    color:#ffffff;
  }}
</style>

<script src="app/static/model/viewer3d.js?v=2"></script>
"""
