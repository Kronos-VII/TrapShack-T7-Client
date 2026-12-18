// The frame around the pages: title bar, mode panels, Steam friends, toasts.
// Everything shown here comes from Steam, the game folder or the player.
(function () {
  "use strict";

  var T7 = window.T7;
  var native = window.getExternal();
  var $ = function (id) {
    return document.getElementById(id);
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

  /* ── Window frame ── */
  document.querySelectorAll("[data-window]").forEach(function (button) {
    button.onclick = function () {
      ask("windowAction", button.dataset.window);
    };
  });
  document.querySelectorAll("[data-edge]").forEach(function (edge) {
    edge.onmousedown = function (e) {
      if (e.button === 0) ask("windowAction", edge.dataset.edge);
    };
  });
  $("topbar").addEventListener("mousedown", function (e) {
    if (e.button !== 0 || e.target.closest("button")) return;
    ask("windowAction", e.detail === 2 ? "maximize" : "drag");
  });

  /* ── Navigation ── */
  var ink = $("navInk");
  function moveInk() {
    var active = document.querySelector(".nav-btn.active");
    if (!active) return;
    ink.style.width = active.offsetWidth - 28 + "px";
    ink.style.transform = "translateX(" + (active.offsetLeft + 14) + "px)";
  }
  var page = "main";
  document.addEventListener("t7-page", function (e) {
    page = e.detail;
    document.body.classList.toggle("is-home", page === "main");
    requestAnimationFrame(moveInk);
    updateMotion();
  });
  document.querySelector("[data-go]").onclick = function () {
    T7.setPage("main");
  };
  window.addEventListener("resize", moveInk);
  document.body.classList.add("is-home");

  /* ── Toasts ── */
  T7.toast = function (title, body, action) {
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
      var button = el("button", "btn btn-primary", action.label);
      button.type = "button";
      button.onclick = function () {
        close();
        action.run();
      };
      toast.append(button);
    }
    var dismiss = el("button", "toast-close");
    dismiss.type = "button";
    dismiss.setAttribute("aria-label", "Dismiss");
    dismiss.innerHTML = T7.icon("close");
    dismiss.onclick = close;
    toast.append(dismiss);
    $("toasts").append(toast);
    setTimeout(close, action ? 12000 : 6000);
  };

  /* ── Mode panels ── */
  // Footage from the player's own copy of the game: file, start and end.
  var FOOTAGE = {
    zm: ["zm_frontend_load.mkv", 0.5, 44],
    cp: ["cp_lotustowers_load_loadingmovie.mkv", 1.5, 14.5],
  };
  var bars = {};
  var deck = $("deck");
  var videoFolder = "";
  var gamePath = ask("getGamePath");
  if (window.T7_VIDEO_BASE) videoFolder = window.T7_VIDEO_BASE;
  else if (gamePath)
    videoFolder =
      "file:///" +
      String(gamePath)
        .replace(/\\/g, "/")
        .split("/")
        .map(encodeURIComponent)
        .join("/")
        .replace("%3A", ":") +
      "/video/";

  function makeVideo(bar, clip) {
    var video = document.createElement("video");
    video.muted = true;
    video.playsInline = true;
    video.disablePictureInPicture = true;
    video.preload = "auto";
    video.addEventListener("loadedmetadata", function () {
      video.currentTime = clip[1];
    });
    video.addEventListener("seeked", function () {
      video.classList.add("ready");
    });
    video.addEventListener("timeupdate", function () {
      if (video.currentTime >= clip[2]) video.currentTime = clip[1];
    });
    video.addEventListener("ended", function () {
      video.currentTime = clip[1];
      if (bar.playing) video.play().catch(function () {});
    });
    // The artwork behind it stays when the game has no such file.
    video.addEventListener("error", function () {
      bar.video = null;
      video.remove();
    });
    video.src = videoFolder + clip[0];
    bar.node.querySelector(".bar-media").append(video);
    return video;
  }

  document.querySelectorAll(".bar").forEach(function (node) {
    var mode = node.dataset.mode;
    var bar = { node: node, video: null, playing: false, hover: false };
    bars[mode] = bar;
    node.querySelector(".bar-pick").onclick = function () {
      selectMode(mode);
    };
    node.addEventListener("mouseenter", function () {
      bar.hover = true;
      updateMotion();
    });
    node.addEventListener("mouseleave", function () {
      bar.hover = false;
      updateMotion();
    });
  });

  function selectMode(mode) {
    if (!bars[mode]) mode = "mp";
    T7.mode = mode;
    try {
      localStorage.setItem("trapshack_mode", mode);
    } catch (e) {}
    Object.keys(bars).forEach(function (key) {
      var chosen = key === mode;
      bars[key].node.classList.toggle("selected", chosen);
      bars[key].node.querySelector(".bar-pick").tabIndex = chosen ? -1 : 0;
    });
    bars[mode].node.querySelector(".bar-slot").append(deck);
    updatePlay();
    updateMotion();
  }

  // The panels' pictures keep the size of the open panel, so opening one
  // uncovers more of its picture instead of stretching it.
  function sizeBars() {
    var width = $("bars").clientWidth;
    if (width)
      $("bars").style.setProperty("--media", Math.ceil(width * 0.78) + "px");
  }
  new ResizeObserver(sizeBars).observe($("bars"));

  /* ── Motion: only while somebody can see it ── */
  var gameRunning = false;
  function calm() {
    return (
      T7.setting("reducedMotion") ||
      matchMedia("(prefers-reduced-motion: reduce)").matches
    );
  }
  function updateMotion() {
    var visible = page === "main" && !document.hidden && !gameRunning;
    var footage = T7.setting("backgroundVideo") !== false && videoFolder;
    Object.keys(bars).forEach(function (mode) {
      var bar = bars[mode];
      if (footage && FOOTAGE[mode] && !bar.video && !bar.tried) {
        bar.tried = true;
        bar.video = makeVideo(bar, FOOTAGE[mode]);
      }
      if (!bar.video) return;
      bar.video.hidden = !footage;
      var play =
        visible && footage && !calm() && (mode === T7.mode || bar.hover);
      if (play === bar.playing) return;
      bar.playing = play;
      if (play) bar.video.play().catch(function () {});
      else bar.video.pause();
    });
    var burning = visible && footage && !calm() && T7.mode === "mp";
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

  // The artwork leans a few pixels towards the pointer.
  $("mainPage").addEventListener("pointermove", function (e) {
    if (calm()) return;
    var style = $("bars").style;
    style.setProperty("--px", (0.5 - e.clientX / innerWidth).toFixed(3));
    style.setProperty("--py", (0.5 - e.clientY / innerHeight).toFixed(3));
  });

  /* ── Play ── */
  var playBtn = $("playBtn");
  var installed = null;
  var starting = 0;
  function updatePlay() {
    var missing = installed && !installed[T7.mode];
    var busy = Date.now() < starting;
    playBtn.classList.toggle("busy", busy);
    playBtn.disabled = gameRunning || busy || !!missing;
    $("playLabel").textContent = gameRunning
      ? "In game"
      : busy
        ? "Starting"
        : missing
          ? "Not installed"
          : "Play";
  }
  T7.launching = function () {
    starting = Date.now() + 15000;
    updatePlay();
    setTimeout(updatePlay, 15100);
  };

  /* ── Game folder ── */
  function checkInstall() {
    var info = readJson(ask("getModeFilesInfo"));
    if (!info.multiplayer) return;
    installed = {
      mp: info.multiplayer.count > 0,
      zm: info.zombies.count > 0,
      cp: info.campaign.count > 0,
    };
    var size =
      info.multiplayer.size + info.zombies.size + info.campaign.size;
    $("gameDetail").textContent = T7.formatSize(size) + " installed";
    Object.keys(bars).forEach(function (mode) {
      bars[mode].node.classList.toggle("missing", !installed[mode]);
    });
    updatePlay();
  }
  var tile = $("gameTile");
  var menu = $("gameMenu");
  function openGameMenu(open) {
    menu.classList.toggle("open", open);
    tile.setAttribute("aria-expanded", String(open));
  }
  tile.onclick = function (e) {
    e.stopPropagation();
    openGameMenu(!menu.classList.contains("open"));
  };
  document.addEventListener("click", function () {
    openGameMenu(false);
  });
  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape") openGameMenu(false);
  });

  /* ── Steam friends ── */
  var MODES = { mp: "Multiplayer", zm: "Zombies", cp: "Campaign" };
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
    var ids = Object.keys(wanted);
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
  function avatar(node, id, name) {
    node.dataset.id = id;
    if (pictures[id]) {
      showPicture(node);
      return node;
    }
    node.textContent = (Array.from(String(name || "?").trim())[0] || "?")
      .toUpperCase();
    if (id && id !== "0" && !(id in wanted) && !(" " + id in wanted)) {
      wanted[id] = 8;
      if (!fetching) {
        fetching = true;
        setTimeout(fetchPictures, 0);
      }
    }
    return node;
  }

  var ORDER = { open: 0, client: 1, online: 2, offline: 3 };
  var STATE = {
    open: "Party open",
    client: "In TrapShack",
    online: "Online",
    offline: "Offline",
  };
  function describe(f) {
    if (f.state !== "open" || !f.party) return STATE[f.state];
    return (
      MODES[f.party.mode] +
      (f.party.inMatch ? " on " : ", next up ") +
      mapName(f.party.map)
    );
  }
  function join(f) {
    if (ask("joinFriend", f.id)) refreshFriends();
    else
      T7.showMessage(
        "Party closed",
        f.name + "'s party just closed. Ask them to open it or invite you."
      );
  }
  function joinButton(f) {
    var button = el("button", "btn btn-primary", "Join");
    button.type = "button";
    button.setAttribute("aria-label", "Join " + f.name);
    button.onclick = function () {
      join(f);
    };
    return button;
  }
  function capacity(party) {
    var meter = el("span", "capacity");
    var seats = el("span", "seats");
    seats.setAttribute("aria-hidden", "true");
    for (var i = 0; i < party.max; i++)
      seats.append(el("i", i < party.players ? "taken" : ""));
    meter.append(seats, party.players + " of " + party.max);
    return meter;
  }
  function person(f, className) {
    var node = el("div", className + " is-" + f.state);
    var text = el("span", "person-text");
    text.append(
      el("span", "person-name", f.name),
      el("span", "person-state", describe(f))
    );
    node.append(avatar(el("span", "avatar"), f.id, f.name), text);
    node.title = f.name;
    return node;
  }

  function emptyText(state, friends) {
    if (state.playing)
      return "Black Ops III is running. Use the friends menu in the game.";
    if (!state.connected) return "Open Steam and sign in to see your friends.";
    return friends.length
      ? "None of your Steam friends are online right now."
      : "Friends you add on Steam show up here.";
  }

  function renderDock(friends, state) {
    var dock = $("railList");
    var around = friends.filter(function (f) {
      return f.state !== "offline";
    });
    if (!around.length) {
      dock.replaceChildren(el("p", "quiet", emptyText(state, friends)));
      return;
    }
    var nodes = [];
    var room = Math.max(2, Math.floor((dock.clientWidth - 60) / 58));
    around.forEach(function (f) {
      var cost = f.state === "open" ? 5 : f.state === "client" ? 3 : 1;
      if (around.length <= 3 && cost < 3) cost = 3;
      if (room < cost) cost = 1;
      if (room < 1) return;
      room -= cost;
      var node = person(f, cost > 1 ? "person" : "person person-small");
      if (f.state === "open" && cost > 1) node.append(joinButton(f));
      nodes.push(node);
    });
    if (around.length > nodes.length) {
      var more = el("button", "more", "+" + (around.length - nodes.length));
      more.type = "button";
      more.setAttribute("aria-label", "See all friends");
      more.onclick = function () {
        T7.setPage("friends");
      };
      nodes.push(more);
    }
    dock.replaceChildren.apply(dock, nodes);
  }

  function renderPage(friends, state) {
    var list = $("friendsList");
    if (!friends.length) {
      list.replaceChildren(el("p", "quiet", emptyText(state, friends)));
      return;
    }
    var groups = [
      ["open", "Open parties"],
      ["client", "In TrapShack"],
      ["online", "Online"],
      ["offline", "Offline"],
    ];
    var nodes = [];
    groups.forEach(function (group) {
      var members = friends.filter(function (f) {
        return f.state === group[0];
      });
      if (!members.length) return;
      var section = el("section", "friend-group group-" + group[0]);
      var head = el("h3", "", group[1]);
      head.append(el("span", "", String(members.length)));
      var rows = el("div", "friend-rows");
      members.forEach(function (f) {
        var node = person(f, group[0] === "open" ? "person party" : "person");
        if (f.state === "open") {
          if (f.party) {
            node.classList.add("party-" + f.party.mode);
            node.append(capacity(f.party));
          }
          node.append(joinButton(f));
        }
        rows.append(node);
      });
      section.append(head, rows);
      nodes.push(section);
    });
    list.replaceChildren.apply(list, nodes);
  }

  var lastState = "";
  var lastOpen = null;
  var current = { friends: [] };
  var joining = false;
  function render() {
    var friends = (current.friends || []).slice().sort(function (a, b) {
      return (
        ORDER[a.state] - ORDER[b.state] || a.name.localeCompare(b.name)
      );
    });
    renderDock(friends, current);
    renderPage(friends, current);

    var status = $("steamStatus");
    status.classList.toggle("is-on", !!current.connected);
    status.textContent = current.connected
      ? "Steam connected"
      : current.playing
        ? "In game"
        : "Steam is closed";
    var online = friends.filter(function (f) {
      return f.state !== "offline";
    }).length;
    $("navFriends").textContent = online || "";
    if (current.me && current.me !== "0")
      avatar($("myAvatar"), current.me, current.myName);
    if (!$("playerName").value && current.myName)
      $("playerName").placeholder = current.myName;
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
        updatePlay();
        updateMotion();
      }
      render();
      if (current.connected) announceParties();
    }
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
  new ResizeObserver(render).observe($("railList"));

  /* ── Start ── */
  var remembered = "";
  try {
    remembered = localStorage.getItem("trapshack_mode");
  } catch (e) {}
  sizeBars();
  selectMode(remembered || "mp");
  document.fonts.ready.then(moveInk);
  refreshFriends();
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
  setTimeout(checkInstall, 400);
  requestAnimationFrame(function () {
    document.body.classList.add("loaded");
  });
})();
