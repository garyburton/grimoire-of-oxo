"""Screenshots page.html at 4x with a Chrome driven by browser-harness (run inside it: the helpers js, cdp,
new_tab, wait_for_load, capture_screenshot are its own). Writes page.png, layout.json.
The sprites' white and black copies give pack.py the sprites' alpha."""
import json
import shutil
import time
from pathlib import Path

ART = Path("/workspace/grimoire-of-oxo/tools/art")
new_tab((ART / "page.html").as_uri())
wait_for_load()
cdp("Emulation.setDeviceMetricsOverride", width=240, height=310, deviceScaleFactor=4, mobile=False)
js("document.fonts.ready.then(() => 1)")
time.sleep(1.5)
shutil.copy(capture_screenshot(), ART / "page.png")
(ART / "layout.json").write_text(json.dumps(js("window.layout()")))
cdp("Emulation.clearDeviceMetricsOverride")
print("captured")
