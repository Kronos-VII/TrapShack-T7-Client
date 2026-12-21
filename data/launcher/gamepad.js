// Controller support for the launcher: Xbox, PlayStation and other pads the
// browser knows, in its standard button layout.
(function () {
  "use strict";

  var A = 0, B = 1, Y = 3, LB = 4, RB = 5, START = 9;
  var UP = 12, DOWN = 13, LEFT = 14, RIGHT = 15;
  var DEAD = 0.5; // how far a stick must go to count as a direction
  var FIRST_REPEAT = 380, REPEAT = 110;

  var root = document.documentElement;
  var held = {};
  var running = false;

  function padMode(on) {
    root.classList.toggle("pad-mode", on);
  }
  // The mouse takes over again as soon as it moves.
  document.addEventListener("mousemove", function () {
    padMode(false);
  });

  function visible(node) {
    if (node.disabled || node.closest("[hidden], [inert]")) return false;
    var rect = node.getBoundingClientRect();
    if (rect.width < 2 || rect.height < 2) return false;
    if (rect.bottom < 0 || rect.top > innerHeight) return false;
    var style = getComputedStyle(node);
    return style.visibility !== "hidden" && style.display !== "none";
  }

  // An open popup or menu keeps the focus inside it.
  function scope() {
    var popups = document.querySelectorAll(
      ".popup-backdrop.active, .workshop-overlay.active"
    );
    if (popups.length) return popups[popups.length - 1];
    var menu = document.querySelector(".menu.open, .menu.active");
    if (menu && visible(menu)) return menu;
    return document.body;
  }

  function targets() {
    var nodes = scope().querySelectorAll(
      "button, a[href], input, select, textarea, [tabindex]:not([tabindex='-1'])"
    );
    var result = [];
    for (var i = 0; i < nodes.length; i++)
      if (visible(nodes[i])) result.push(nodes[i]);
    return result;
  }

  function center(node) {
    var r = node.getBoundingClientRect();
    return { x: r.left + r.width / 2, y: r.top + r.height / 2, r: r };
  }

  function focus(node) {
    if (!node) return;
    padMode(true);
    node.focus({ preventScroll: true });
    node.scrollIntoView({ block: "nearest", inline: "nearest" });
  }

  // Picks the nearest control in that direction, preferring ones in line.
  function move(dx, dy) {
    var all = targets();
    var current = document.activeElement;
    if (!current || all.indexOf(current) < 0) {
      focus(scope().querySelector(".active") && all.indexOf(scope().querySelector(".active")) >= 0
        ? scope().querySelector(".active")
        : all[0]);
      return;
    }
    var from = center(current);
    var best = null;
    var bestScore = Infinity;
    all.forEach(function (node) {
      if (node === current) return;
      var to = center(node);
      var along = (to.x - from.x) * dx + (to.y - from.y) * dy;
      if (along <= 1) return;
      var across = Math.abs((to.x - from.x) * dy + (to.y - from.y) * dx);
      var score = along + across * 2.5;
      if (score < bestScore) {
        bestScore = score;
        best = node;
      }
    });
    if (best) focus(best);
  }

  // Sliders and lists change with left and right instead of moving on.
  function adjust(node, step) {
    if (node.tagName === "SELECT") {
      var index = node.selectedIndex + step;
      if (index < 0 || index >= node.options.length) return true;
      node.selectedIndex = index;
      node.dispatchEvent(new Event("input", { bubbles: true }));
      node.dispatchEvent(new Event("change", { bubbles: true }));
      return true;
    }
    if (node.type === "range") {
      if (step > 0) node.stepUp();
      else node.stepDown();
      node.dispatchEvent(new Event("input", { bubbles: true }));
      node.dispatchEvent(new Event("change", { bubbles: true }));
      return true;
    }
    return false;
  }

  function direction(dx, dy) {
    var node = document.activeElement;
    if (dx && node && root.classList.contains("pad-mode") && adjust(node, dx))
      return;
    move(dx, dy);
  }

  function press() {
    var node = document.activeElement;
    if (!node || node === document.body) {
      move(0, 1);
      return;
    }
    padMode(true);
    if (node.tagName === "INPUT" && node.type !== "range") return;
    node.click();
  }

  function back() {
    padMode(true);
    var esc = new KeyboardEvent("keydown", { key: "Escape", bubbles: true });
    var popup = scope();
    if (popup !== document.body) {
      document.dispatchEvent(esc);
      // Popups that ignore Escape close with their own button.
      if (popup.classList.contains("active")) {
        var close = popup.querySelector(".popup-close:not([hidden]), [data-close]");
        if (close && visible(close)) close.click();
      }
      return;
    }
    if (window.T7) T7.setPage("main");
  }

  function switchPage(step) {
    if (scope() !== document.body) return;
    var tabs = Array.prototype.slice.call(document.querySelectorAll(".nav-btn"));
    var at = tabs.findIndex(function (tab) {
      return tab.classList.contains("active");
    });
    var next = tabs[(at + step + tabs.length) % tabs.length];
    if (next) {
      next.click();
      focus(next);
    }
  }

  var actions = {};
  actions[A] = press;
  actions[B] = back;
  actions[LB] = function () {
    switchPage(-1);
  };
  actions[RB] = function () {
    switchPage(1);
  };
  actions[Y] = function () {
    if (scope() === document.body && window.T7) T7.setPage("friends");
  };
  actions[START] = function () {
    if (scope() !== document.body || !window.T7) return;
    T7.setPage("main");
    var play = document.getElementById("playBtn");
    if (play && !play.disabled) focus(play);
  };
  actions[UP] = function () {
    direction(0, -1);
  };
  actions[DOWN] = function () {
    direction(0, 1);
  };
  actions[LEFT] = function () {
    direction(-1, 0);
  };
  actions[RIGHT] = function () {
    direction(1, 0);
  };

  // A button that is held repeats like a key, for moving through lists.
  function handle(name, down, now, repeats) {
    var state = held[name];
    if (!down) {
      delete held[name];
      return;
    }
    if (!state) {
      held[name] = { next: now + FIRST_REPEAT };
      actions[name]();
    } else if (repeats && now >= state.next) {
      state.next = now + REPEAT;
      actions[name]();
    }
  }

  function scroller(node) {
    for (; node && node !== document.body; node = node.parentElement) {
      var style = getComputedStyle(node);
      if (
        /(auto|scroll)/.test(style.overflowY) &&
        node.scrollHeight > node.clientHeight
      )
        return node;
    }
    return document.querySelector(".page.active .settings-body") ||
      document.querySelector(".page.active");
  }

  function poll() {
    var pads = navigator.getGamepads ? navigator.getGamepads() : [];
    var any = false;
    var now = performance.now();
    var pressed = {};
    var scroll = 0;
    for (var i = 0; i < pads.length; i++) {
      var pad = pads[i];
      if (!pad || !pad.connected || pad.mapping !== "standard") continue;
      any = true;
      pad.buttons.forEach(function (button, index) {
        if (button.pressed) pressed[index] = true;
      });
      var x = pad.axes[0] || 0;
      var y = pad.axes[1] || 0;
      if (y < -DEAD) pressed[UP] = true;
      if (y > DEAD) pressed[DOWN] = true;
      if (x < -DEAD) pressed[LEFT] = true;
      if (x > DEAD) pressed[RIGHT] = true;
      if (Math.abs(pad.axes[3] || 0) > 0.2) scroll = pad.axes[3];
    }
    // The launcher is not the game: nothing happens while it is in the
    // background.
    if (document.hasFocus() && !document.hidden) {
      [A, B, Y, LB, RB, START].forEach(function (name) {
        handle(name, !!pressed[name], now, false);
      });
      [UP, DOWN, LEFT, RIGHT].forEach(function (name) {
        handle(name, !!pressed[name], now, true);
      });
      if (scroll) {
        var target = scroller(document.activeElement);
        if (target) target.scrollTop += scroll * 18;
      }
    } else {
      // A button still down when the launcher comes back was not meant for it.
      held = {};
      Object.keys(pressed).forEach(function (name) {
        held[name] = { next: Infinity };
      });
    }
    running = any;
    if (any) requestAnimationFrame(poll);
  }

  function start() {
    if (!running) {
      running = true;
      requestAnimationFrame(poll);
    }
  }
  window.addEventListener("gamepadconnected", start);
  start();
})();
