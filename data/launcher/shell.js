// The frame around the pages: window buttons, Play, party, Steam friends,
// menus and notifications. Everything shown comes from Steam, the game folder
// or the player.
(function () {
  "use strict";

  var T7 = window.T7;
  var native = window.getExternal();
  var $ = function (id) {
    return document.getElementById(id);
  };
  var all = function (selector) {
    return Array.prototype.slice.call(document.querySelectorAll(selector));
  };
  var ask = function (name) {
    var args = Array.prototype.slice.call(arguments, 1);
    try {
      return native[name].apply(native, args);
    } catch (e) {
      return undefined;
    }
  };
  var readJson = function (text) {
    try {
      return JSON.parse(text) || {};
    } catch (e) {
      return {};
    }
  };
  var el = function (tag, className, text) {
    var node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  var button = function (className, icon, label) {
    var node = el("button", className);
    node.type = "button";
    if (icon) node.innerHTML = T7.icon(icon);
    if (label) node.append(label);
    return node;
  };
  var recall = function (key) {
    try {
      return localStorage.getItem(key) || "";
    } catch (e) {
      return "";
    }
  };
  var remember = function (key, value) {
    try {
      localStorage.setItem(key, value);
    } catch (e) {}
  };

  /* ── Window frame ── */
  all("[data-window]").forEach(function (node) {
    node.onclick = function () {
      ask("windowAction", node.dataset.window);
    };
  });
  all("[data-edge]").forEach(function (edge) {
    edge.onmousedown = function (e) {
      if (e.button === 0) ask("windowAction", edge.dataset.edge);
    };
  });
  $("topbar").addEventListener("mousedown", function (e) {
    if (e.button !== 0 || e.target.closest("button")) return;
    ask("windowAction", e.detail === 2 ? "maximize" : "drag");
  });
  function markMaximized() {
    document.documentElement.classList.toggle(
      "is-maximized",
      innerWidth >= screen.availWidth && innerHeight >= screen.availHeight - 2
    );
  }
  addEventListener("resize", markMaximized);
  markMaximized();

  /* ── Navigation ── */
  var page = "main";
  document.addEventListener("t7-page", function (e) {
    page = e.detail;
    document.body.classList.toggle("is-home", page === "main");
    closeMenus();
    updateMotion();
  });
  document.querySelector("[data-go]").onclick = function () {
    T7.setPage("main");
  };
  all("[data-goto]").forEach(function (node) {
    node.onclick = function () {
      if (node.dataset.goto === "library")
        T7.filterLibrary(node.dataset.filter || "");
      T7.setPage(node.dataset.goto);
    };
  });

  /* ── Menus ── */
  var openMenu = null;
  function closeMenus() {
    if (!openMenu) return;
    openMenu.menu.classList.remove("open");
    if (openMenu.owner) openMenu.owner.setAttribute("aria-expanded", "false");
    openMenu = null;
  }
  function showMenu(menu, owner) {
    var same = openMenu && openMenu.menu === menu && openMenu.owner === owner;
    closeMenus();
    if (same) return false;
    openMenu = { menu: menu, owner: owner };
    menu.classList.add("open");
    if (owner) owner.setAttribute("aria-expanded", "true");
    return true;
  }
  document.addEventListener("click", closeMenus);
  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape" && openMenu) {
      var owner = openMenu.owner;
      closeMenus();
      if (owner) owner.focus();
    }
    if (
      openMenu &&
      (e.key === "ArrowDown" || e.key === "ArrowUp") &&
      document.activeElement.tagName !== "SELECT"
    ) {
      var items = Array.prototype.slice.call(
        openMenu.menu.querySelectorAll("button:not(:disabled)")
      );
      var at = items.indexOf(document.activeElement);
      var next = items[at + (e.key === "ArrowDown" ? 1 : -1)] || items[0];
      if (next) next.focus();
      e.preventDefault();
    }
  });
  document.addEventListener(
    "scroll",
    function (e) {
      if (openMenu && openMenu.menu === $("contextMenu") && e.target !== document)
        closeMenus();
    },
    true
  );
  addEventListener("blur", closeMenus);
  addEventListener("resize", closeMenus);
  // items: {icon, label, run, danger, off} or null for a line.
  T7.menu = function (owner, items) {
    var menu = $("contextMenu");
    if (openMenu && openMenu.owner === owner) {
      closeMenus();
      return;
    }
    menu.replaceChildren.apply(
      menu,
      items.filter(function (item) {
        return item !== undefined;
      }).map(function (item) {
        if (!item) return el("hr");
        var node = button(item.danger ? "is-danger" : "", item.icon, item.label);
        node.setAttribute("role", "menuitem");
        node.disabled = !!item.off;
        node.onclick = function () {
          closeMenus();
          item.run();
        };
        return node;
      })
    );
    showMenu(menu, owner);
    var box = owner.getBoundingClientRect();
    var left = Math.min(box.right, innerWidth - 12) - menu.offsetWidth;
    var top = box.bottom + 6;
    if (top + menu.offsetHeight > innerHeight - 12)
      top = box.top - menu.offsetHeight - 6;
    menu.style.left = Math.max(12, left) + "px";
    menu.style.top = Math.max(12, top) + "px";
  };
  var tile = $("gameTile");
  tile.onclick = function (e) {
    e.stopPropagation();
    showMenu($("gameMenu"), tile);
  };

  /* ── Notifications ── */
  var notes = [];
  function renderNotes() {
    var menu = $("bellMenu");
    var head = el("div", "bell-head", "Notifications");
    if (notes.length) {
      var clear = button("", "", "Clear all");
      clear.onclick = function (e) {
        e.stopPropagation();
        notes = [];
        renderNotes();
      };
      head.append(clear);
    }
    var nodes = [head];
    if (!notes.length)
      nodes.push(el("p", "quiet", "Nothing new. Invites, open parties and finished downloads show up here."));
    notes.forEach(function (note) {
      var node = el("div", "bell-item");
      var title = el("strong");
      title.append(el("span", "", note.title), el("time", "", note.time));
      node.append(title, note.body || "");
      nodes.push(node);
    });
    menu.replaceChildren.apply(menu, nodes);
  }
  $("bellBtn").onclick = function (e) {
    e.stopPropagation();
    $("bellDot").hidden = true;
    renderNotes();
    $("toasts").replaceChildren();
    showMenu($("bellMenu"), $("bellBtn"));
  };
  $("bellMenu").onclick = function (e) {
    e.stopPropagation();
  };

  T7.toast = function (title, body, action) {
    notes.unshift({
      title: title,
      body: body || "",
      time: new Date().toLocaleTimeString([], {
        hour: "2-digit",
        minute: "2-digit",
      }),
    });
    notes.length = Math.min(notes.length, 20);
    $("bellDot").hidden = false;

    var toast = el("div", "toast");
    var text = el("div", "toast-text");
    text.append(el("strong", "", title), el("span", "", body || ""));
    toast.append(text);
    var close = function () {
      if (!toast.isConnected || toast.classList.contains("leaving")) return;
      toast.classList.add("leaving");
      setTimeout(function () {
        toast.remove();
      }, 220);
    };
    if (action) {
      var act = button("btn btn-primary", "", action.label);
      act.onclick = function () {
        close();
        action.run();
      };
      toast.append(act);
    }
    var dismiss = button("toast-close", "close");
    dismiss.setAttribute("aria-label", "Dismiss");
    dismiss.onclick = close;
    toast.append(dismiss);
    $("toasts").append(toast);
    while ($("toasts").children.length > 4) $("toasts").firstChild.remove();
    setTimeout(close, action ? 12000 : 6000);
  };

  /* ── Mode ── */
  var MODES = { mp: "Multiplayer", zm: "Zombies", cp: "Campaign" };
  var TAGS = {
    mp: "Private Matches",
    zm: "Zombies Experience",
    cp: "Story Experience",
  };
  var LETTERS = { mp: "multiplayer", zm: "zombies", cp: "campaign" };
  var PARTY_SIZE = { mp: 18, zm: 4, cp: 4 };
  function selectMode(mode) {
    if (!MODES[mode]) mode = "zm";
    T7.mode = mode;
    remember("trapshack_mode", mode);
    all(".mode[data-mode]").forEach(function (node) {
      var chosen = node.dataset.mode === mode;
      node.classList.toggle("selected", chosen);
      node.setAttribute("aria-pressed", String(chosen));
    });
    $("titleMode").querySelector("img").src =
      "img/title-" + LETTERS[mode] + ".webp";
    $("tagMode").textContent = TAGS[mode];
    updatePlay();
    renderParty();
  }
  all(".mode[data-mode]").forEach(function (node) {
    node.onclick = function () {
      selectMode(node.dataset.mode);
    };
    node.ondblclick = function () {
      if (!playBtn.disabled) playBtn.click();
    };
  });
  $("mapsCard").onclick = function () {
    T7.filterLibrary("map");
    T7.setPage("library");
  };
  var defaultMode = $("settingsLaunchMode");
  defaultMode.value = recall("trapshack_default_mode");
  if (defaultMode.selectedIndex < 0) defaultMode.selectedIndex = 0;
  defaultMode.onchange = function () {
    remember("trapshack_default_mode", defaultMode.value);
    if (defaultMode.value) selectMode(defaultMode.value);
  };

  /* ── Switches that stand for a launch option ── */
  function optionCard(name) {
    return document.querySelector(
      '.launch-option-card[data-option="' + name + '"]'
    );
  }
  function showOptions() {
    all("[data-mirror]").forEach(function (node) {
      var inverse = node.dataset.mirror[0] === "!";
      var on = optionCard(node.dataset.mirror.replace("!", "")).classList
        .contains("active");
      node.classList.toggle("active", on !== inverse);
      node.setAttribute("aria-pressed", String(on !== inverse));
    });
  }
  all("[data-mirror]").forEach(function (node) {
    node.onclick = function () {
      optionCard(node.dataset.mirror.replace("!", "")).click();
    };
  });
  document.addEventListener("t7-options", showOptions);
  showOptions();
  /* ── Finding a setting ── */
  var search = $("settingsSearch");
  var opened = false;
  function searchSettings() {
    var words = search.value.toLowerCase().split(/\s+/).filter(Boolean);
    var body = document.querySelector(".settings-body");
    function hit(text) {
      text = text.toLowerCase();
      return words.every(function (word) {
        return text.indexOf(word) >= 0;
      });
    }
    var sizes = $("assetPoolsFieldset");
    var found = 0;
    all(".settings-tab").forEach(function (tab) {
      var name = tab.dataset.title;
      var page = body.querySelector('[data-stab="' + tab.dataset.stab + '"]');
      page.dataset.title = name;
      var any = false;
      page.querySelectorAll(".settings-section").forEach(function (section) {
        // The sizes have cards inside, which count by themselves.
        if (section === sizes) return;
        var head = section.querySelector(".card-head");
        var rows = section.querySelectorAll(".settings-row");
        var whole = hit(name + " " + (head || section).textContent);
        if (!rows.length) whole = whole || hit(section.textContent);
        var some = whole;
        rows.forEach(function (row) {
          var ok = whole || hit(row.textContent + " " + (row.dataset.find || ""));
          row.classList.toggle("no-hit", !ok);
          some = some || ok;
        });
        section.classList.toggle("no-hit", !some);
        any = any || some;
      });
      page.classList.toggle("no-hit", !any);
      if (any) found++;
    });
    var inSizes = !!sizes.querySelector(".settings-section:not(.no-hit)");
    sizes.classList.toggle("no-hit", !inSizes);
    if (words.length && !opened) opened = !sizes.open;
    if (opened) sizes.open = !!words.length && inSizes;
    if (!words.length) opened = false;
    document
      .querySelector(".settings-layout")
      .classList.toggle("is-searching", !!words.length);
    if (words.length) {
      setIcon($("settingsTabIcon").parentElement, "i-search");
      $("settingsTabTitle").textContent = "Search";
      $("settingsTabDesc").textContent = "Every setting that fits.";
    } else document.querySelector(".settings-tab.active").click();
    body.scrollTop = 0;
    $("settingsNone").hidden = !words.length || !!found;
    $("settingsNone").textContent =
      "Nothing is called \u201c" + search.value.trim() + "\u201d. Try another word.";
  }
  search.oninput = searchSettings;
  search.onkeydown = function (e) {
    if (e.key !== "Escape" || !search.value) return;
    e.stopPropagation();
    search.value = "";
    searchSettings();
  };
  all(".settings-tab").forEach(function (tab) {
    tab.addEventListener("click", function () {
      if (!search.value) return;
      search.value = "";
      searchSettings();
    });
  });

  /* ── Look ── */
  var speed = $("settingsAnimSpeed");
  function showSpeed() {
    var value = Number(speed.value) || 100;
    document.documentElement.style.setProperty("--speed", 100 / value);
    speed.style.setProperty("--at", ((value - 50) / 100) * 100 + "%");
    $("settingsAnimSpeedValue").textContent = value + "%";
  }
  T7.resetLook = function () {
    speed.value = 100;
    remember("trapshack_speed", "100");
    showSpeed();
    defaultMode.selectedIndex = 0;
    remember("trapshack_default_mode", defaultMode.value);
    showQuality();
  };
  speed.value = recall("trapshack_speed") || 100;
  speed.oninput = function () {
    showSpeed();
    remember("trapshack_speed", speed.value);
  };
  showSpeed();
  var quality = $("settingsBackgroundQuality");
  function showQuality() {
    var high = T7.setting("backgroundVideo") !== false;
    quality.value = high ? "high" : "low";
    document.body.classList.toggle("low-backgrounds", !high);
    updateMotion();
  }
  quality.onchange = function () {
    T7.setSetting("backgroundVideo", quality.value === "high");
    showQuality();
  };

  /* ── Embers: only while somebody can see them ── */
  var gameRunning = false;
  function updateMotion() {
    var burning =
      page === "main" &&
      !document.hidden &&
      !gameRunning &&
      T7.setting("backgroundVideo") !== false &&
      !T7.setting("reducedMotion") &&
      !matchMedia("(prefers-reduced-motion: reduce)").matches;
    if (burning && !embers.running) embers.start();
    else if (!burning) embers.stop();
  }
  document.addEventListener("visibilitychange", updateMotion);
  document.addEventListener("t7-effects", updateMotion);

  var embers = (function () {
    var canvas = $("emberCanvas");
    var paint = canvas.getContext("2d");
    var sparks = [];
    var last = 0;
    var self = { running: false };
    function spark(anywhere) {
      return {
        x: 0.3 + Math.random() * 0.7,
        y: anywhere ? Math.random() : 1.02,
        size: 0.7 + Math.random() * 1.5,
        rise: 0.025 + Math.random() * 0.04,
        sway: Math.random() * 6.28,
        life: 0.35 + Math.random() * 0.5,
      };
    }
    function frame(now) {
      if (!self.running) return;
      requestAnimationFrame(frame);
      // Thirty frames a second are plenty for slow sparks.
      if (now - last < 32) return;
      var step = Math.min((now - last) / 1000, 0.1);
      last = now;
      paint.clearRect(0, 0, canvas.width, canvas.height);
      for (var i = 0; i < sparks.length; i++) {
        var s = sparks[i];
        s.y -= s.rise * step;
        s.sway += step;
        if (s.y < 0.02) sparks[i] = s = spark(false);
        paint.globalAlpha = s.life * Math.min(1, s.y * 3);
        paint.fillStyle = "#ff1f2a";
        paint.beginPath();
        paint.ellipse(
          (s.x + Math.sin(s.sway) * 0.006) * canvas.width,
          s.y * canvas.height,
          s.size,
          s.size * 1.9,
          0.3,
          0,
          6.3
        );
        paint.fill();
      }
    }
    self.start = function () {
      canvas.width = canvas.clientWidth;
      canvas.height = canvas.clientHeight;
      if (!sparks.length)
        for (var i = 0; i < 18; i++) sparks.push(spark(true));
      self.running = true;
      last = performance.now();
      canvas.classList.add("on");
      requestAnimationFrame(frame);
    };
    self.stop = function () {
      self.running = false;
      canvas.classList.remove("on");
    };
    return self;
  })();

  /* ── Play ── */
  var playBtn = $("playBtn");
  var installed = null;
  var looked = false;
  var starting = 0;
  function setIcon(node, name) {
    node.querySelector("use").setAttribute("href", "#" + name);
  }
  function updatePlay() {
    var missing = installed && !installed[T7.mode];
    var busy = Date.now() < starting;
    playBtn.classList.toggle("busy", busy);
    playBtn.disabled = gameRunning || busy || !!missing;
    var label = gameRunning
      ? "In Game"
      : busy
        ? "Starting"
        : missing
          ? "Not Installed"
          : "Play";
    $("playLabel").textContent = label;
    playBtn.classList.toggle("is-long", label.length > 8);

    var ok = !missing && installed;
    $("readyState").classList.toggle("is-off", !ok);
    $("readyTitle").textContent = gameRunning
      ? "Game Running"
      : busy
        ? "Starting the Game"
        : !installed
          ? looked
            ? "Game Not Found"
            : "Checking"
          : missing
            ? MODES[T7.mode] + " Is Missing"
            : "Ready to Play";
    $("readyDetail").textContent = missing
      ? "Install it in Steam"
      : looked && !installed
        ? "Show TrapShack where it is"
        : "Black Ops III (Steam)";
    setIcon($("readyState"), ok || !looked ? "i-check" : "i-alert");
    var fix = $("readyFix");
    fix.hidden = gameRunning || busy || !looked || !!ok;
    fix.textContent = missing ? "Open Steam" : "Choose Folder";
    fix.onclick = function () {
      if (missing) openUrl("steam://nav/games/details/311210");
      else $("setPathBtn").click();
    };
    renderRecent();
    renderWelcome();
    setIcon($("installState"), installed ? "i-check" : "i-alert");
    $("installState").classList.toggle("is-off", !installed);
    $("installTitle").textContent = installed
      ? "Game installation detected"
      : "No game found in this folder";
    $("installDetail").textContent = !installed
      ? "Choose the folder with BlackOps3.exe."
      : missing
        ? "Some game modes are not installed."
        : "Black Ops III is ready to launch.";
  }
  T7.launching = function () {
    starting = Date.now() + 15000;
    updatePlay();
    setTimeout(updatePlay, 15100);
  };
  T7.launchFailed = function () {
    starting = 0;
    updatePlay();
    T7.showMessage(
      "The game did not start",
      "Windows could not start Black Ops III. Restart TrapShack and try again."
    );
  };
  function checkInstall() {
    var info = readJson(ask("getModeFilesInfo"));
    if (!info.multiplayer) return;
    var found = {
      mp: info.multiplayer.count > 0,
      zm: info.zombies.count > 0,
      cp: info.campaign.count > 0,
    };
    installed = found.mp || found.zm || found.cp ? found : null;
    looked = true;
    var size = info.multiplayer.size + info.zombies.size + info.campaign.size;
    $("infoSize").textContent = size
      ? "~ " + (size / 1073741824).toFixed(1) + " GB"
      : "Not found";
    all(".mode[data-mode]").forEach(function (node) {
      node.classList.toggle("missing", !found[node.dataset.mode]);
    });
    updatePlay();
  }

  var nameInput = $("playerName");
  function countName() {
    $("nameCount").textContent = nameInput.value.length + " / 16";
  }
  nameInput.addEventListener("input", function () {
    countName();
    renderParty();
  });
  countName();

  /* ── Steam friends ── */
  var MAPS = {
    mp_aerospace: "Spire",
    mp_apartments: "Evac",
    mp_arena: "Rumble",
    mp_banzai: "Verge",
    mp_biodome: "Aquarium",
    mp_chinatown: "Exodus",
    mp_city: "Rupture",
    mp_conduit: "Rift",
    mp_crucible: "Gauntlet",
    mp_cryogen: "Cryogen",
    mp_ethiopia: "Hunted",
    mp_havoc: "Havoc",
    mp_infection: "Infection",
    mp_kung_fu: "Knockout",
    mp_metro: "Metro",
    mp_miniature: "Micro",
    mp_nuketown_x: "Nuk3town",
    mp_redwood: "Redwood",
    mp_redwood_ice: "Redwood Snow",
    mp_rise: "Rise",
    mp_rome: "Empire",
    mp_ruins: "Citadel",
    mp_sector: "Combine",
    mp_shrine: "Berserk",
    mp_skyjacked: "Skyjacked",
    mp_spire: "Breach",
    mp_stronghold: "Stronghold",
    mp_veiled: "Fringe",
    mp_veiled_heyday: "Fringe Nightfall",
    mp_waterpark: "Splash",
    mp_western: "Outlaw",
    zm_asylum: "Verrückt",
    zm_castle: "Der Eisendrache",
    zm_cosmodrome: "Ascension",
    zm_factory: "The Giant",
    zm_genesis: "Revelations",
    zm_island: "Zetsubou No Shima",
    zm_moon: "Moon",
    zm_prototype: "Nacht der Untoten",
    zm_stalingrad: "Gorod Krovi",
    zm_sumpf: "Shi No Numa",
    zm_temple: "Shangri-La",
    zm_theater: "Kino der Toten",
    zm_tomb: "Origins",
    zm_zod: "Shadows of Evil",
  };
  function mapName(map) {
    return (
      MAPS[map] ||
      map
        .replace(/^(mp|zm|cp)_/, "")
        .replace(/_/g, " ")
        .replace(/\b\w/g, function (c) {
          return c.toUpperCase();
        })
    );
  }

  var pictures = {};
  var wanted = {};
  function fetchPictures() {
    // Those marked with a space already had their turn this round.
    var ids = Object.keys(wanted).filter(function (key) {
      return key[0] !== " ";
    });
    // A few at a time keeps the page responsive.
    for (var i = 0; i < Math.min(ids.length, 6); i++) {
      var id = ids[i];
      var image = ask("avatar", id);
      if (image) {
        pictures[id] = image;
        delete wanted[id];
        document
          .querySelectorAll('.avatar[data-id="' + id + '"]')
          .forEach(showPicture);
      } else if (--wanted[id] <= 0) {
        delete wanted[id];
      } else {
        // Steam is still downloading it, so let the others go first.
        var left = wanted[id];
        delete wanted[id];
        wanted[" " + id] = left;
      }
    }
    var retry = Object.keys(wanted).filter(function (key) {
      return key[0] === " ";
    });
    var fresh = Object.keys(wanted).length - retry.length;
    if (!fresh)
      retry.forEach(function (key) {
        wanted[key.slice(1)] = wanted[key];
        delete wanted[key];
      });
    if (Object.keys(wanted).length)
      setTimeout(fetchPictures, fresh ? 30 : 1200);
    else fetching = false;
  }
  var fetching = false;
  function showPicture(node) {
    var image = el("img");
    image.alt = "";
    image.src = pictures[node.dataset.id];
    node.replaceChildren(image);
  }
  function avatar(id, dot) {
    var node = el("span", dot ? "avatar" : "avatar no-dot");
    node.dataset.id = id;
    if (pictures[id]) {
      showPicture(node);
      return node;
    }
    node.innerHTML = '<img src="img/logo-avatar.webp" alt="" />';
    if (id && id !== "0" && !(id in wanted) && !(" " + id in wanted)) {
      wanted[id] = 8;
      if (!fetching) {
        fetching = true;
        setTimeout(fetchPictures, 0);
      }
    }
    return node;
  }

  var current = { friends: [] };
  var invited = [];
  var sortBy = recall("trapshack_friend_sort") === "name" ? "name" : "online";
  var ORDER = { open: 0, client: 1, online: 2, offline: 3 };

  function inGame(f) {
    return (f.state === "open" && f.party && f.party.inMatch) || !!f.game;
  }
  function describe(f) {
    if (f.state === "open" && f.party)
      return (
        (f.party.inMatch ? "In Game" : "In Lobby") +
        " – Black Ops III (" +
        MODES[f.party.mode] +
        ")"
      );
    if (f.state === "open") return "Party Open";
    if (f.state === "client") return "In Menus";
    if (f.state === "offline") return "Offline";
    if (f.game === "bo3") return "In Game – Black Ops III";
    return f.game ? "In Another Game" : "Online";
  }
  function byId(id) {
    return (current.friends || []).filter(function (f) {
      return f.id === id;
    })[0];
  }
  // Names of picked friends, for while Steam is reconnecting.
  var names = {};
  function join(f) {
    if (ask("joinFriend", f.id)) refreshFriends();
    else
      T7.showMessage(
        "Party closed",
        f.name + "'s party just closed. Ask them to open it or invite you."
      );
  }
  function setInvited(f, on) {
    if (gameRunning) {
      T7.toast("The game is running", "Invite friends from the friends menu in the game.");
      return;
    }
    if (on && f.state === "offline") {
      T7.toast(f.name + " is offline", "You can invite them once they are online.");
      return;
    }
    if (on && invited.length + 1 >= PARTY_SIZE[T7.mode]) {
      T7.toast("Your party is full", MODES[T7.mode] + " has room for " + PARTY_SIZE[T7.mode] + " players.");
      return;
    }
    invited = invited.filter(function (id) {
      return id !== f.id;
    });
    if (on) {
      invited.push(f.id);
      names[f.id] = f.name;
      T7.toast(f.name + " added to your party", "They get a Steam invite as soon as your lobby is open.");
    }
    render();
  }
  T7.takeInvites = function () {
    return invited.join(",");
  };
  function openUrl(url) {
    ask("openUrl", url);
  }
  $("workshopLinkBtn").onclick = function () {
    openUrl("https://steamcommunity.com/app/311210/workshop/");
  };
  function friendMenu(owner, f) {
    var chosen = invited.indexOf(f.id) >= 0;
    T7.menu(owner, [
      f.state === "open"
        ? { icon: "playline", label: "Join party", run: function () { join(f); } }
        : undefined,
      {
        icon: chosen ? "leave" : "invite",
        label: chosen ? "Remove from party" : "Invite to party",
        off: !chosen && f.state === "offline",
        run: function () { setInvited(f, !chosen); },
      },
      null,
      { icon: "message", label: "Send a message", run: function () { openUrl("steam://friends/message/" + f.id); } },
      { icon: "steam", label: "View Steam profile", run: function () { openUrl("steam://url/SteamIDPage/" + f.id); } },
    ]);
  }

  function friendRow(f) {
    var row = el("div", "friend is-" + f.state);
    var text = el("span", "seat-text");
    text.append(el("span", "seat-name", f.name), el("span", "seat-state", describe(f)));
    if (f.party && f.party.map)
      row.title = mapName(f.party.map) + ", " + f.party.players + " of " + f.party.max + " players";
    row.append(avatar(f.id, f.state === "open"), text);
    if (f.state === "open") {
      var go = button("btn btn-primary", "playline", "Join");
      go.setAttribute("aria-label", "Join " + f.name);
      go.onclick = function () {
        join(f);
      };
      row.append(go);
    }
    var chosen = invited.indexOf(f.id) >= 0;
    var ask = button("btn", chosen ? "check" : "invite", chosen ? "Added" : "Invite");
    ask.setAttribute("aria-label", (chosen ? "Remove " : "Invite ") + f.name);
    ask.setAttribute("aria-pressed", String(chosen));
    ask.onclick = function () {
      setInvited(f, !chosen);
    };
    var more = button("btn friend-dots", "dots");
    more.setAttribute("aria-label", "More about " + f.name);
    more.onclick = function (e) {
      e.stopPropagation();
      friendMenu(more, f);
    };
    row.append(ask, more);
    return row;
  }

  /* ── Steam: opened quietly when the friends list needs it ── */
  var STEAM_PATIENCE = 45000;
  var steamSince = 0;
  var steamSeen = false;
  function steamView() {
    if (current.connected) return "ready";
    if (current.steam === "missing") return "missing";
    var waiting = Date.now() - steamSince < STEAM_PATIENCE;
    if (current.steam === "closed") return waiting ? "opening" : "closed";
    if (current.playing) return "playing";
    if (waiting) return "connecting";
    return current.steam === "signedOut" ? "signedOut" : "stuck";
  }
  function openSteam(show) {
    steamSince = Date.now();
    steamSeen = false;
    ask("openSteam", !!show);
    render();
  }
  // For anything that needs friends. Does nothing when Steam is already there,
  // and only tries once: after that it is up to the Open Steam button.
  var steamTried = false;
  function needSteam() {
    if (steamTried || steamView() !== "closed") return;
    steamTried = true;
    openSteam(false);
    T7.toast(
      "Opening Steam",
      "It starts in the background. Your friends appear here in a moment."
    );
  }
  function watchSteam() {
    // After a game or a short drop the launcher connects again by itself.
    if (current.connected || (current.playing && current.steam !== "closed")) {
      steamSince = Date.now();
      steamSeen = true;
      return;
    }
    if (current.steam === "closed") {
      // Closed again by hand, so there is nothing to wait for.
      if (steamSeen) steamSince = 0;
      steamSeen = false;
    } else if (!steamSeen) {
      // Just found running: give it time to sign in and answer.
      steamSeen = true;
      steamSince = Date.now();
    }
  }
  function listNote(view) {
    var notes = {
      ready: ["users", "No friends yet", "Friends you add on Steam show up here."],
      opening: ["", "Opening Steam", "Your friends appear here as soon as it is ready."],
      connecting: ["", "Connecting to Steam", "Your friends appear here in a moment."],
      closed: ["steam", "Steam is closed", "Your friends list comes from Steam.", "Open Steam", false],
      signedOut: ["steam", "Sign in to Steam", "Sign in once and your friends appear here by themselves.", "Open Steam", true],
      stuck: ["steam", "Steam is not answering", "Open Steam and check that you are signed in and online.", "Open Steam", true],
      missing: ["steam", "Steam is not installed", "You need Steam to play Black Ops III with friends.", "Get Steam"],
      playing: ["pad", "You are in a game", "Invite friends from Social in the game. This list comes back when you close it."],
    };
    var note = notes[view];
    var node = el("div", "list-note");
    node.setAttribute("role", "status");
    if (note[0]) node.innerHTML = T7.icon(note[0]);
    else node.append(el("span", "spinner"));
    node.append(el("strong", "", note[1]), el("p", "", note[2]));
    if (note[3]) {
      var act = button("btn btn-primary", "", note[3]);
      act.onclick = function () {
        if (view === "missing") openUrl("https://store.steampowered.com/about/");
        else openSteam(note[4]);
      };
      node.append(act);
    }
    return node;
  }
  // Nobody to show, but there are friends: the search or the filter hides them.
  function noMatch() {
    var query = $("friendSearch").value.trim();
    var hidden = $("friendFilter").value !== "all";
    var node = el("div", "list-note");
    node.setAttribute("role", "status");
    node.innerHTML = T7.icon("users");
    node.append(
      el("strong", "", query ? "No friend called \u201c" + query + "\u201d" : "Nobody here right now"),
      el(
        "p",
        "",
        hidden
          ? "The list only shows some of your friends."
          : "The search looks through your Steam friends by name."
      )
    );
    var act = button("btn", "", hidden ? "Show all friends" : "Clear search");
    act.onclick = function () {
      if (hidden) {
        $("friendFilter").value = "all";
        $("friendFilter").dispatchEvent(new Event("change", { bubbles: true }));
      } else $("friendSearch").value = "";
      renderFriends();
    };
    node.append(act);
    return node;
  }
  var shownView = "";
  // Drawing the list again must not take the focus away from it.
  function keepFocus(draw) {
    var node = document.activeElement;
    var panel = node && node.closest("[data-friends]");
    var label = panel && node.getAttribute("aria-label");
    draw();
    if (!label || node.isConnected) return;
    // The word in front changes between Invite and Remove.
    var name = label.slice(label.indexOf(" "));
    var again = Array.prototype.filter.call(
      panel.querySelectorAll("[aria-label]"),
      function (other) {
        return other.className === node.className &&
          other.getAttribute("aria-label").slice(-name.length) === name;
      }
    )[0];
    if (again) again.focus();
  }

  function renderFriends() {
    shownView = steamView();
    var friends = (current.friends || []).slice().sort(function (a, b) {
      return (
        (sortBy === "online" ? ORDER[a.state] - ORDER[b.state] : 0) ||
        a.name.localeCompare(b.name)
      );
    });
    var query = $("friendSearch").value.trim().toLowerCase();
    var filter = $("friendFilter").value;
    var matching = friends.filter(function (f) {
      return (
        f.name.toLowerCase().indexOf(query) >= 0 &&
        (filter === "all" ||
          (filter === "online" && f.state !== "offline") ||
          (filter === "offline" && f.state === "offline") ||
          (filter === "game" && inGame(f)))
      );
    });
    keepFocus(function () {
      all("[data-friends]").forEach(function (panel) {
        var list = panel.querySelector("[data-friends-list]");
        var shown = panel.closest("#friendsPage") ? matching : friends;
        panel.querySelector("[data-friends-count]").textContent =
          "(" + shown.length + ")";
        if (!shown.length)
          list.replaceChildren(friends.length ? noMatch() : listNote(shownView));
        else list.replaceChildren.apply(list, shown.map(friendRow));
      });
    });
    var count = function (test) {
      return current.connected ? String(friends.filter(test).length) : "\u2013";
    };
    $("statFriends").textContent = current.connected ? friends.length : "\u2013";
    $("statOnline").textContent = count(function (f) {
      return f.state !== "offline";
    });
    $("statGame").textContent = count(inGame);
    $("statParty").textContent = count(function (f) {
      return f.state === "open";
    });
  }

  function seat(id, name, state, leader) {
    var node = el("div", leader ? "seat is-leader" : "seat");
    var text = el("span", "seat-text");
    var title = el("span", "seat-name");
    title.append(el("b", "", name));
    title.title = name;
    if (leader) title.insertAdjacentHTML("beforeend", T7.icon("crown"));
    text.append(title, el("span", "seat-state", state));
    node.append(avatar(id, leader ? current.connected : true), text);
    return node;
  }
  function inviteFriends() {
    T7.setPage("friends");
    $("friendSearch").focus();
  }
  function leaveParty() {
    if (!invited.length) {
      T7.toast("You are on your own", "There is nobody in your party to leave.");
      return;
    }
    invited = [];
    render();
  }
  function renderParty() {
    var size = PARTY_SIZE[T7.mode] || 4;
    invited = invited.filter(function (id) {
      // An empty list only means that Steam is reconnecting.
      if (!current.connected) return true;
      var f = byId(id);
      return f && f.state !== "offline";
    });
    all("[data-party]").forEach(function (panel) {
      var seats = [
        seat(
          current.me || "0",
          nameInput.value.trim() || current.myName || "You",
          "Party Leader",
          true
        ),
      ];
      invited.forEach(function (id) {
        var f = byId(id) || { id: id, name: names[id] };
        var node = seat(id, f.name, "Invite goes out when you play");
        var drop = button("icon-btn", "close");
        drop.setAttribute("aria-label", "Remove " + f.name);
        drop.onclick = function () {
          setInvited(f, false);
        };
        node.append(drop);
        seats.push(node);
      });
      // The Play page has room for four. More people are on the Friends page.
      var home = !panel.closest("#friendsPage");
      if (home && seats.length > 4) {
        var rest = button("seat is-empty");
        var number = el("span", "plus avatar no-dot", "+" + (seats.length - 3));
        rest.append(number, "More players");
        rest.onclick = function () {
          T7.setPage("friends");
        };
        seats.splice(3, seats.length, rest);
      }
      while (seats.length < 4) {
        var empty = button("seat is-empty");
        var plus = el("span", "plus avatar no-dot");
        plus.innerHTML = T7.icon("plus");
        empty.append(plus, "Invite to Party");
        empty.onclick = inviteFriends;
        seats.push(empty);
      }
      var slots = panel.querySelector("[data-party-slots]");
      slots.classList.toggle("is-group", invited.length > 1);
      slots.replaceChildren.apply(slots, seats);
      panel.querySelector("[data-party-count]").textContent =
        1 + invited.length + " / " + size + " Players";
    });
  }
  all("[data-party-invite]").forEach(function (node) {
    node.onclick = inviteFriends;
  });
  all("[data-party-leave]").forEach(function (node) {
    node.onclick = leaveParty;
  });
  all("[data-party-menu]").forEach(function (node) {
    node.onclick = function (e) {
      e.stopPropagation();
      T7.menu(node, [
        { icon: "invite", label: "Invite friends", run: inviteFriends },
        {
          icon: "lock",
          label: "Private match settings",
          run: function () {
            T7.setPage("settings");
            document.querySelector('.settings-tab[data-stab="match"]').click();
          },
        },
        null,
        { icon: "leave", label: "Leave party", danger: true, off: !invited.length, run: leaveParty },
      ]);
    };
  });
  all("[data-friends-sort]").forEach(function (node) {
    node.value = sortBy;
    node.onchange = function () {
      sortBy = node.value;
      remember("trapshack_friend_sort", sortBy);
      all("[data-friends-sort]").forEach(function (other) {
        other.value = sortBy;
      });
      renderFriends();
    };
  });
  $("friendSearch").oninput = renderFriends;
  $("friendFilter").onchange = renderFriends;
  $("friendsRefresh").onclick = function () {
    needSteam();
    lastState = "";
    refreshFriends();
  };
  // Steam calls the last part of an account's ID its friend code.
  function friendCode() {
    try {
      return current.connected
        ? String(BigInt(current.me) - BigInt("76561197960265728"))
        : "";
    } catch (e) {
      return "";
    }
  }
  $("addFriendBtn").onclick = function () {
    needSteam();
    var code = friendCode();
    $("friendCode").textContent = code || "Waiting for Steam";
    $("friendCodeCopy").disabled = !code;
    $("friendCodeCopy").textContent = "Copy";
    $("addFriendPopup").classList.add("active");
  };
  $("friendCodeCopy").onclick = function () {
    var range = document.createRange();
    range.selectNodeContents($("friendCode"));
    var selection = getSelection();
    selection.removeAllRanges();
    selection.addRange(range);
    if (document.execCommand("copy")) $("friendCodeCopy").textContent = "Copied";
    selection.removeAllRanges();
  };
  function closeAddFriend() {
    $("addFriendPopup").classList.remove("active");
    $("addFriendBtn").focus();
  }
  all('[data-close="addFriendPopup"]').forEach(function (node) {
    node.onclick = closeAddFriend;
  });
  $("addFriendPopup").addEventListener("click", function (e) {
    if (e.target === this) closeAddFriend();
  });
  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape" && $("addFriendPopup").classList.contains("active"))
      closeAddFriend();
  });
  // The only button here that brings Steam to the front, and it says so.
  $("addFriendSteam").onclick = function () {
    closeAddFriend();
    openUrl("steam://openurl/https://steamcommunity.com/my/friends/add");
  };

  var lastState = "";
  var lastOpen = null;
  var joining = false;
  function render() {
    renderFriends();
    renderParty();
    var status = $("steamStatus");
    status.classList.toggle("is-on", !!current.connected || !!current.playing);
    status.textContent = {
      ready: "Steam Linked",
      playing: "In Game",
      opening: "Opening Steam",
      connecting: "Connecting",
      closed: current.playing ? "In Game" : "Steam Is Closed",
      signedOut: "Steam Signed Out",
      stuck: "Steam Not Ready",
      missing: "Steam Missing",
    }[steamView()];
    if (current.myName) nameInput.placeholder = current.myName;
    renderWelcome();
  }
  function announceParties() {
    var open = {};
    current.friends.forEach(function (f) {
      if (f.state !== "open") return;
      open[f.id] = true;
      if (lastOpen && !lastOpen[f.id])
        T7.toast(f.name + " opened a party", f.party ? describe(f) : "", {
          label: "Join",
          run: function () {
            join(f);
          },
        });
    });
    lastOpen = open;
  }
  function refreshFriends() {
    var text = ask("friendsState");
    if (!text) return;
    if (text !== lastState) {
      lastState = text;
      current = readJson(text);
      current.friends = current.friends || [];
      if (gameRunning !== !!current.playing) {
        gameRunning = !!current.playing;
        starting = 0;
        // Their invites are on the way now.
        if (gameRunning) invited = [];
        updatePlay();
        updateMotion();
      }
      watchSteam();
      render();
      if ($("addFriendPopup").classList.contains("active") && friendCode()) {
        $("friendCode").textContent = friendCode();
        $("friendCodeCopy").disabled = false;
      }
      if (current.connected) announceParties();
    } else if (steamView() !== shownView) render();
    if (current.error) T7.showMessage("Invite", current.error);
    // An invite accepted in Steam starts the game, which then joins the host.
    if (current.joining && !current.playing && !joining) {
      joining = true;
      T7.toast("Joining " + current.joining, "Starting Black Ops III.");
      playBtn.disabled = false;
      T7.joining = true;
      playBtn.click();
      T7.joining = false;
    } else if (!current.joining) {
      joining = false;
    }
  }

  /* ── Updates ── */
  var RELEASE_PAGE =
    "https://github.com/Kronos-VII/TrapShack-T7-Client/releases/latest";
  var update = { phase: "idle" };
  var updateOffered = ""; // the version the popup already showed this time
  var updateAsked = false; // the button was pressed, so say what came of it
  var updateTimer = 0;
  function megabytes(bytes) {
    return (bytes / 1048576).toFixed(1) + " MB";
  }
  function updatePopupOpen() {
    return $("updatePopup").classList.contains("active");
  }
  function showUpdatePopup() {
    updateOffered = update.version;
    $("updatePopup").classList.add("active");
    renderUpdate();
    $("updateNow").focus();
  }
  function closeUpdatePopup() {
    if (update.phase === "ready") return;
    if (update.phase === "downloading") ask("cancelUpdate");
    $("updatePopup").classList.remove("active");
  }
  function renderUpdate() {
    var phase = update.phase;
    var checking = phase === "checking";
    var loading = phase === "downloading";
    var ready = phase === "ready";
    var failed = phase === "failed";
    var name = "TrapShack T7 v" + update.version;

    $("updateCard").classList.toggle("is-new", !!update.newer);
    $("updateTitle").textContent = update.newer
      ? name + " is available"
      : "TrapShack T7" + (update.installed ? " v" + update.installed : "");
    $("updateDetail").textContent = checking
      ? "Looking for a new version."
      : loading || ready
        ? "Installing the new version."
        : failed
          ? update.error
          : update.newer
            ? "You have v" + update.installed + "."
            : phase === "current"
              ? "You have the latest version."
              : "Press the button to look for a new version.";
    $("updateBtnLabel").textContent = checking
      ? "Checking"
      : update.newer
        ? "Update Now"
        : "Check for Updates";
    $("updateBtn").classList.toggle("btn-primary", !!update.newer);
    $("updateBtn").disabled = checking || ready;

    if (!updatePopupOpen()) return;
    var percent = ready
      ? 100
      : Math.min(100, Math.floor((100 * update.received) / update.size) || 0);
    $("updatePopupTitle").textContent = ready
      ? "Restarting TrapShack"
      : loading
        ? "Updating TrapShack"
        : failed
          ? "The update did not finish"
          : "Update available";
    $("updateFrom").textContent = "v" + update.installed;
    $("updateTo").textContent = "v" + update.version;
    $("updateText").textContent = ready
      ? "The new version opens by itself."
      : loading
        ? "Downloading " +
          megabytes(update.received) +
          " of " +
          megabytes(update.size)
        : failed
          ? update.error
          : "Everyone playing together needs the same version. It is a " +
            megabytes(update.size) +
            " download, and TrapShack restarts when it is done.";
    $("updateBar").hidden = !loading && !ready;
    $("updateBar").setAttribute("aria-valuenow", percent);
    $("updateBar").firstChild.style.transform = "scaleX(" + percent / 100 + ")";
    $("updateClose").hidden = ready;
    $("updateLater").hidden = ready;
    $("updateNow").hidden = loading || ready;
    $("updateLater").textContent = loading
      ? "Cancel"
      : failed
        ? "Open Download Page"
        : "Later";
    $("updateNow").textContent = failed ? "Try Again" : "Update Now";
  }
  function watchUpdate() {
    clearTimeout(updateTimer);
    var before = update.phase;
    update = readJson(ask("updateState"));
    if (!update.phase) return;
    renderUpdate();
    if (update.phase === "ready" && before !== "ready") {
      remember("trapshack_updated_to", update.version);
      setTimeout(function () {
        ask("restartToUpdate");
      }, 900);
      return;
    }
    if (update.phase === "checking" || update.phase === "downloading") {
      updateTimer = setTimeout(watchUpdate, 150);
      return;
    }
    if (before === "checking") {
      if (updateAsked && update.phase === "available") showUpdatePopup();
      updateAsked = false;
      offerUpdate();
    }
  }
  // By itself the popup opens once for each version, and waits while the game
  // runs or another popup is open.
  function offerUpdate() {
    if (
      update.phase !== "available" ||
      updateOffered === update.version ||
      gameRunning ||
      joining ||
      Date.now() < starting ||
      document.querySelector(".popup-backdrop.active, .workshop-overlay.active")
    )
      return;
    showUpdatePopup();
  }
  function checkForUpdate(asked) {
    if (
      update.phase === "downloading" ||
      update.phase === "ready" ||
      updatePopupOpen()
    )
      return;
    updateAsked = !!asked;
    ask("checkForUpdate");
    watchUpdate();
  }
  function installUpdate() {
    if (ask("installUpdate") === "playing") {
      $("updatePopup").classList.remove("active");
      T7.toast("The game is running", "Close Black Ops III, then update.");
      return;
    }
    watchUpdate();
  }
  $("updateBtn").onclick = function () {
    if (update.newer) showUpdatePopup();
    else checkForUpdate(true);
  };
  $("updateNow").onclick = installUpdate;
  $("updateLater").onclick = function () {
    if (update.phase === "failed") openUrl(RELEASE_PAGE);
    closeUpdatePopup();
  };
  $("updateClose").onclick = closeUpdatePopup;
  document.addEventListener("keydown", function (e) {
    // A download is only stopped with its own button.
    if (
      e.key === "Escape" &&
      updatePopupOpen() &&
      update.phase !== "downloading"
    )
      closeUpdatePopup();
  });
  function startUpdates() {
    var installedVersion = ask("getVersion");
    if (
      installedVersion &&
      recall("trapshack_updated_to") === installedVersion
    ) {
      remember("trapshack_updated_to", "");
      T7.toast("TrapShack is up to date", "You now have v" + installedVersion + ".");
    }
    checkForUpdate();
    setInterval(checkForUpdate.bind(null, false), 30 * 60 * 1000);
    setInterval(offerUpdate, 2000);
  }

  /* ── Zombies records ── */
  function playTime(seconds) {
    var minutes = Math.round(seconds / 60);
    if (minutes < 60) return minutes + " min";
    var rest = minutes % 60;
    return Math.floor(minutes / 60) + " h" + (rest ? " " + rest + " min" : "");
  }
  function matchDay(started) {
    var day = new Date(started * 1000);
    var today = new Date();
    var yesterday = new Date();
    yesterday.setDate(today.getDate() - 1);
    if (day.toDateString() === today.toDateString()) return "Today";
    if (day.toDateString() === yesterday.toDateString()) return "Yesterday";
    return day.toLocaleDateString(undefined, {
      day: "numeric",
      month: "short",
      year: day.getFullYear() === today.getFullYear() ? undefined : "numeric",
    });
  }
  function company(players) {
    if (!players.length) return "Solo";
    if (players.length === 1) return "With " + players[0];
    return (
      "With " +
      players.slice(0, -1).join(", ") +
      " and " +
      players[players.length - 1]
    );
  }
  function recordRow(match, detail) {
    var row = el("div", "record-row");
    var text = el("div", "record-text");
    var name = match.title || mapName(match.map);
    text.append(el("strong", "", name), el("span", "", company(match.players)));
    text.firstChild.title = name;
    text.lastChild.title = match.players.join(", ");
    var round = el("div", "record-round");
    round.append(el("span", "", "Round"), el("strong", "", String(match.round)));
    row.append(text, el("span", "record-detail", detail), round);
    return row;
  }
  function fillRecords(list, rows, message) {
    list.replaceChildren.apply(list, rows);
    if (rows.length) return;
    var empty = el("div", "record-empty");
    empty.innerHTML = T7.icon("trophy");
    empty.append(el("span", "", message));
    list.append(empty);
  }
  var shownRecords = null;
  function showRecords() {
    var text = ask("zombieRecords") || "";
    var today = new Date().toDateString();
    if (shownRecords === today + text) return;
    shownRecords = today + text;
    var records = readJson(text);
    var best = records.best || [];
    var recent = records.recent || [];
    $("recordBest").textContent = best.length ? best[0].round : "–";
    $("recordMatches").textContent = records.matches || 0;
    $("recordMaps").textContent = best.length;
    $("recordTime").textContent = playTime(records.seconds || 0);
    fillRecords(
      $("recordBestList"),
      best.map(function (match) {
        return recordRow(match, matchDay(match.started));
      }),
      "Reach round 2 in Zombies to set your first record."
    );
    fillRecords(
      $("recordRecentList"),
      recent.map(function (match) {
        return recordRow(
          match,
          matchDay(match.started) +
            ", " +
            playTime(match.seconds) +
            (match.cheats ? ", not a record" : "")
        );
      }),
      "Your matches show up here."
    );
  }
  document.addEventListener("t7-page", function (e) {
    if (e.detail === "records") showRecords();
  });
  // A match may be going on right now.
  setInterval(function () {
    if (page === "records" && !document.hidden) showRecords();
  }, 5000);

  /* ── Jump back in: maps to start with one click ── */
  // Everybody with the game has these.
  var FIRST_MAPS = ["zm_zod", "mp_sector", "mp_havoc", "mp_spire"];
  function modeOf(map) {
    var mode = map.slice(0, 2);
    return map[2] === "_" && (mode === "zm" || mode === "mp") ? mode : "";
  }
  T7.chooseMode = selectMode;
  function recentMaps() {
    var workshop = {};
    T7.library().forEach(function (item) {
      if (item.type === "map" && modeOf(item.internalName || ""))
        workshop[item.internalName] = item;
    });
    var picks = [];
    function add(map, title, detail) {
      if (
        picks.length >= 4 ||
        !(MAPS[map] || workshop[map]) ||
        (installed && !installed[modeOf(map)]) ||
        picks.some(function (pick) {
          return pick.map === map;
        })
      )
        return;
      picks.push({
        map: map,
        title: (workshop[map] && workshop[map].name) || title || mapName(map),
        detail: detail,
        item: workshop[map],
      });
    }
    var records = readJson(ask("zombieRecords") || "");
    (records.recent || []).forEach(function (match) {
      add(
        match.map,
        match.title,
        "Round " +
          match.round +
          ", " +
          matchDay(match.started).replace(/^[TY].*day$/, function (day) {
            return day.toLowerCase();
          })
      );
    });
    Object.keys(workshop).forEach(function (map) {
      add(map, "", "From your library");
    });
    FIRST_MAPS.forEach(function (map) {
      add(map, "", MODES[modeOf(map)]);
    });
    return picks;
  }
  var shownRecent = "";
  function renderRecent() {
    var off = gameRunning || Date.now() < starting;
    var maps = recentMaps();
    var state = JSON.stringify([off, maps]);
    // Building them again would take the focus away.
    if (state === shownRecent) return;
    shownRecent = state;
    $("recentMaps").replaceChildren.apply(
      $("recentMaps"),
      maps.map(function (pick) {
        var node = button("shortcut", modeOf(pick.map) === "zm" ? "skull" : "crosshair");
        if (pick.item && pick.item.image) {
          var image = el("img");
          image.alt = "";
          image.onerror = function () {
            image.remove();
          };
          image.src = pick.item.image;
          node.firstElementChild.replaceWith(image);
        }
        var text = el("span");
        text.append(el("strong", "", pick.title), el("span", "", pick.detail));
        node.append(text);
        node.insertAdjacentHTML("beforeend", T7.icon("play"));
        node.title = "Play " + pick.title;
        node.disabled = off;
        node.onclick = function () {
          T7.playMap(pick.map, !!pick.item);
        };
        return node;
      })
    );
  }
  document.addEventListener("t7-library", renderRecent);
  document.addEventListener("t7-page", renderRecent);

  /* ── The first start, and the guide ── */
  function popup(id, open, first) {
    $(id).classList.toggle("active", open);
    // A window that is still hidden cannot take the focus.
    if (open && first) setTimeout(first.focus.bind(first), 60);
  }
  function step(id, done, text, label, run) {
    var node = $(id);
    node.classList.toggle("is-done", done);
    node.querySelector(":scope > div span").textContent = text;
    var act = node.querySelector("button");
    act.hidden = !label;
    act.textContent = label || "";
    act.onclick = run;
  }
  function renderWelcome() {
    if (!$("welcomePopup").classList.contains("active")) return;
    step(
      "welcomeGame",
      !!installed,
      installed ? "Found on this PC." : looked ? "Show TrapShack where it is installed." : "Looking for it.",
      looked && !installed ? "Choose Folder" : "",
      function () {
        $("setPathBtn").click();
      }
    );
    var view = steamView();
    var waiting = view === "opening" || view === "connecting";
    step(
      "welcomeSteam",
      view === "ready" || view === "playing",
      {
        ready: "Connected. Your friends show up by themselves.",
        playing: "Connected.",
        opening: "Opening Steam.",
        connecting: "Connecting.",
        missing: "You need Steam to play with friends.",
        signedOut: "Sign in to Steam.",
      }[view] || "Open it to play with friends.",
      waiting || view === "ready" || view === "playing"
        ? ""
        : view === "missing"
          ? "Get Steam"
          : "Open Steam",
      function () {
        if (view === "missing") openUrl("https://store.steampowered.com/about/");
        else openSteam(view !== "closed");
      }
    );
    var name = $("welcomeName").querySelector("input");
    if (current.myName && !name.value && document.activeElement !== name)
      name.value = current.myName.slice(0, 16);
    $("welcomeName").classList.toggle("is-done", !!name.value.trim());
  }
  function openWelcome() {
    $("welcomeName").querySelector("input").value = recall("trapshack_welcomed")
      ? nameInput.value
      : "";
    popup("welcomePopup", true, $("welcomeDone"));
    renderWelcome();
  }
  function startWelcome() {
    if (!recall("trapshack_welcomed") && ask("isNewPlayer") === true)
      openWelcome();
  }
  $("setupAgainBtn").onclick = openWelcome;
  $("welcomeName").querySelector("input").oninput = renderWelcome;
  $("welcomeDone").onclick = function () {
    var name = $("welcomeName").querySelector("input").value.trim();
    if (name) {
      nameInput.value = name;
      nameInput.dispatchEvent(new Event("input"));
      ask("savePlayerName", name);
    }
    remember("trapshack_welcomed", "1");
    popup("welcomePopup", false);
    playBtn.focus();
  };
  $("guideAgainBtn").onclick = $("guideBtn").onclick = function () {
    popup("guidePopup", true, document.querySelector("#guidePopup .btn-primary"));
  };
  function closeGuide() {
    popup("guidePopup", false);
  }
  all('[data-close="guidePopup"]').forEach(function (node) {
    node.onclick = closeGuide;
  });
  $("guidePopup").addEventListener("click", function (e) {
    if (e.target === this) closeGuide();
  });
  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape" && $("guidePopup").classList.contains("active"))
      closeGuide();
  });
  $("guideAddFriend").onclick = function () {
    popup("guidePopup", false);
    $("addFriendBtn").click();
  };

  /* ── What's new ── */
  // The page gets the release notes as they are written for GitHub.
  function writeNews(text) {
    var box = $("newsText");
    box.textContent = "";
    var list = null;
    var begun = false;
    text.split(/\r?\n/).forEach(function (line) {
      if (/^\*\*New in this version\*\*/.test(line)) {
        begun = true;
        return;
      }
      if (!begun) return;
      var item = /^- (.+)/.exec(line);
      var heading = /^\*([^*].*)\*$/.exec(line);
      if (heading) {
        box.appendChild(document.createElement("h4")).textContent = heading[1];
        list = null;
      } else if (item) {
        list = list || box.appendChild(document.createElement("ul"));
        var row = list.appendChild(document.createElement("li"));
        item[1].split("**").forEach(function (part, index) {
          var words = part.replace(/`/g, "");
          if (index % 2)
            row.appendChild(document.createElement("b")).textContent = words;
          else row.appendChild(document.createTextNode(words));
        });
      }
    });
    return !!box.childNodes.length;
  }
  function openNews() {
    if (!writeNews(String(ask("news") || ""))) return;
    popup("newsPopup", true, document.querySelector("#newsPopup .btn-primary"));
    $("newsText").scrollTop = 0;
  }
  function startNews() {
    var version = ask("getVersion");
    var seen = recall("trapshack_news");
    if (!version || seen === version) return;
    remember("trapshack_news", version);
    // Everything is new to a new player.
    if (recall("trapshack_welcomed") || ask("isNewPlayer") === false)
      openNews();
  }
  all('[data-close="newsPopup"]').forEach(function (node) {
    node.onclick = popup.bind(null, "newsPopup", false);
  });
  $("newsPopup").addEventListener("click", function (e) {
    if (e.target === this) popup("newsPopup", false);
  });
  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape") popup("newsPopup", false);
  });
  $("newsBtn").onclick = openNews;

  // An older Low-Latency preset made the game draw on one core. Offer the way
  // back once; whoever wants it like that is not asked again.
  function offerTwoCores() {
    if (recall("trapshack_two_cores")) return;
    // Nobody sees a note behind an open window.
    if (document.querySelector(".popup-backdrop.active")) {
      setTimeout(offerTwoCores, 2000);
      return;
    }
    var saved = {};
    try {
      saved = JSON.parse(ask("getGameSettings") || "{}");
    } catch (e) {}
    if (saved.SerializeRender === undefined) return;
    if (String(saved.SerializeRender) === "0") return;
    remember("trapshack_two_cores", "1");
    T7.toast(
      "Your game could run faster",
      "An older graphics preset makes it draw on one processor core.",
      {
        label: "Fix It",
        run: function () {
          if (ask("setGameSetting", "SerializeRender", "0") === "ok") {
            T7.setSetting("twoCores", true);
            $("settingsTwoCores").classList.add("active");
            T7.toast("Fixed", "It is on from the next start of the game.");
          } else
            T7.showMessage(
              "Draw on Two Cores",
              "The setting could not be saved. Close the game and try again."
            );
        },
      }
    );
  }

  /* ── Start ── */
  selectMode(defaultMode.value || recall("trapshack_mode") || "zm");
  showQuality();
  render();
  refreshFriends();
  document.addEventListener("t7-page", function (e) {
    if (e.detail === "friends") needSteam();
  });
  // Slower in the background, where nobody is watching the list.
  (function tick() {
    setTimeout(
      function () {
        refreshFriends();
        tick();
      },
      document.hidden ? 5000 : 2000
    );
  })();
  T7.checkInstall = checkInstall;
  startWelcome();
  startNews();
  setTimeout(offerTwoCores, 4000);
  setTimeout(checkInstall, 300);
  setTimeout(startUpdates, 600);
})();
