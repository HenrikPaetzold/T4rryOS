// Once per session; loaded right after the header.

(function () {
  try {
    if (sessionStorage.getItem("intro") || matchMedia("(prefers-reduced-motion: reduce)").matches) return;
    sessionStorage.setItem("intro", "1");
  } catch (e) { return; }

  var head = document.getElementById("head");
  head.appendChild(document.getElementById("intro").content.cloneNode(true));
  var stage = head.lastElementChild;
  stage.firstElementChild.addEventListener("animationend", function (e) {
    if (e.animationName !== "pass") return;
    head.classList.remove("intro");
    stage.remove();
    introDone();
  });
  head.classList.add("intro");
})();
