// Adds the StickDriver simulator, flasher and screen zoom to Paper Terminal.
// Needs fonts.js and screen.js loaded first.
{
  const $ = (selector) => document.querySelector(selector);
  const home = Boolean($(".stickdriver-home"));

  // An address of the old one-page site, ?p=<route>, goes to the page it named.
  const old = new URLSearchParams(location.search).get("p");
  if (home && old && /^[a-z0-9-]+(\/[a-z0-9-]+)*$/i.test(old)) {
    location.replace(`${old === "README" ? "index" : old}.html${location.hash}`);
  }

  // The favicon is the status bar's mark: an amber S over an amber hairline.
  const icon = document.createElement("link");
  icon.rel = "icon";
  const amber = getComputedStyle(document.documentElement).getPropertyValue("--sd-amber").trim() || T.amber;
  icon.href = "data:image/svg+xml," + encodeURIComponent(toSvg(16, 16, (s) => {
    s.clear();
    s.rect(0, 0, 16, 13, T.surface);
    s.hline(0, 13, 16, amber);
    s.text(5, 3, "S", amber, 0, "tl");
  }));
  document.head.append(icon);

  const stage = $(".stage");
  if (stage) driveStick(stage);

  // The flasher shows the version it installs. A site with no release says so.
  const flasher = $("#flash");
  if (flasher) {
    fetch("firmware/manifest.json")
      .then((response) => response.ok ? response.json() : Promise.reject())
      .then((manifest) => { flasher.querySelector(".fw-version").textContent = manifest.version; })
      .catch(() => { flasher.textContent = "No release is published yet."; });
  }

  // Open screen captures at the largest whole scale that fits the viewport.
  const zoom = $("#zoom");
  if (zoom) {
    for (const shot of document.querySelectorAll(".shot")) {
      shot.onclick = () => {
        const img = shot.firstElementChild, enlarged = zoom.querySelector("img");
        const width = Number(img.getAttribute("width")), height = Number(img.getAttribute("height"));
        const scale = Math.max(1, Math.min(3, Math.floor(Math.min(
          (innerWidth * .96 - 40) / width,
          (innerHeight - 190) / height,
        ))));
        enlarged.src = img.src;
        enlarged.alt = img.alt;
        enlarged.width = width * scale;
        enlarged.height = height * scale;
        zoom.querySelector("figcaption").textContent = img.alt;
        zoom.showModal();
      };
    }
    if (!("closedBy" in HTMLDialogElement.prototype)) {
      zoom.onclick = (event) => { if (event.target === zoom) zoom.close(); };
    }
  }
}
