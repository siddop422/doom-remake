#!/usr/bin/env python3
"""Create one self-contained SIDD PSX HTML bundle for the native Windows launcher."""
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
DIST.mkdir(exist_ok=True)

html = (ROOT / "index.html").read_text(encoding="utf-8")
css = (ROOT / "index-webgl2.css").read_text(encoding="utf-8")
webgl2 = (ROOT / "index-webgl2.js").read_text(encoding="utf-8")
webgpu = (ROOT / "index-webgpu.js").read_text(encoding="utf-8")

# Embed CSS so the launcher has no loose sidecar files.
html = html.replace(
    '<link rel="stylesheet" href="index-webgl2.css">',
    "<style>\\n" + css + "\\n</style>",
)
html = html.replace('<link rel="manifest" href="manifest.webmanifest">', "")
html = html.replace('<link rel="icon" href="icon.svg" type="image/svg+xml">', "")

# Escape HTML parser closing-tag sequences inside embedded JS source strings.
def js_source(source: str) -> str:
    return json.dumps(source, ensure_ascii=True, separators=(",", ":")).replace("</", "<\\/")

loader = """<script>
(() => {
  let backend = 'webgl2';
  try { backend = localStorage.getItem('sidd-psx-backend') || 'webgl2'; } catch (_) {}
  const hasWebGPU = !!(navigator.gpu);
  if (backend === 'webgpu' && !hasWebGPU) backend = 'webgl2';
  window.SIDD_BACKEND = backend;
  const cores = { webgl2: __WEBGL2__, webgpu: __WEBGPU__ };
  const script = document.createElement('script');
  script.textContent = cores[backend];
  document.head.appendChild(script);
  window.SIDD_CORE_PROMISE = Promise.resolve();
})();
</script>"""
loader = loader.replace("__WEBGL2__", js_source(webgl2))
loader = loader.replace("__WEBGPU__", js_source(webgpu))

# Replace the loader tag inserted in the previous web build.
pattern = re.compile(r'<script>\\s*\\(\\(\\) => \\{\\s*let backend = \'webgl2\';.*?window\\.SIDD_CORE_PROMISE.*?</script>', re.S)
html, replacements = pattern.subn(lambda _: loader, html, count=1)
if replacements != 1:
    raise SystemExit("Could not find the backend loader in index.html")

out = DIST / "SiddPSX.html"
out.write_text(html, encoding="utf-8", newline="\\n")
print(f"Bundled {out} ({out.stat().st_size} bytes)")
if out.stat().st_size >= 2 * 1024 * 1024:
    raise SystemExit("Self-contained HTML bundle exceeded 2 MB")
