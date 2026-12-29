(function () {
  function icon(name) {
    return (
      '<svg class="i" aria-hidden="true"><use href="#i-' + name + '"></use></svg>'
    );
  }

  var playerName = document.getElementById("playerName");
  var workshopId = document.getElementById("workshopId");
  var workshopStatus = document.getElementById("workshopStatus");
  var modsGrid = document.getElementById("modsGrid");
  var workshopDownloadBtn = document.getElementById("workshopDownloadBtn");
  var workshopProgress = document.getElementById("workshopProgress");
  var workshopProgressFill = document.getElementById("workshopProgressFill");
  var progressFooter = document.getElementById("progressFooter");
  var progressInfo = document.getElementById("progressInfo");
  var progressFill = document.getElementById("progressFill");
  var progressPercent = document.getElementById("progressPercent");
  var progressOpenFolder = document.getElementById("progressOpenFolder");
  var _workshopDownloadFolder = "";
  var manageInstallPopup = document.getElementById("manageInstallPopup");
  var launchOptionCards = document.querySelectorAll(
    "#launchDropdown .launch-option-card"
  );
  var modsPagination = document.getElementById("modsPagination");
  var librarySearchInput = document.getElementById("librarySearchInput");
  var librarySearchClearBtn = document.getElementById("librarySearchClearBtn");
  var libraryItemCount = document.getElementById("libraryItemCount");
  var workshopRefreshBtn = document.getElementById("workshopRefreshBtn");
  var modsItemsCache = [];
  var modsPage = 1;
  var modsPageSize = 24;
  var modsInitialized = false;
  var modsRefreshInFlight = false;
  var modsRefreshQueued = false;
  var libraryViewMode = "grid";
  try {
    if (localStorage.getItem("libraryViewMode") === "list")
      libraryViewMode = "list";
  } catch (e) {}


  var workshopBrowseGrid = document.getElementById("workshopBrowseGrid");
  var workshopSearchInput = document.getElementById("workshopSearchInput");
  var workshopBrowseRefreshBtn = document.getElementById(
    "workshopBrowseRefreshBtn"
  );
  var workshopBrowsePagination = document.getElementById(
    "workshopBrowsePagination"
  );
  var workshopBrowseItems = [];
  var workshopBrowseCurrentPage = 1;
  var workshopBrowseItemsPerPage = 8;
  var workshopBrowseLoading = false;
  var workshopBrowseMode = "browse";
  var workshopBrowseSearchTerm = "";
  var workshopBrowseError = "";
  var workshopBrowseSource = "none";
  var workshopBrowseFetchedSort = "";
  var _workshopBrowsePollInterval = null;

  var workshopOverlay = document.getElementById("workshopOverlay");
  var workshopModal = document.getElementById("workshopModal");
  var workshopModalTitle = document.getElementById("workshopModalTitle");
  var workshopModalClose = document.getElementById("workshopModalClose");
  var workshopModalImage = document.getElementById("workshopModalImage");
  var workshopModalInfo = document.getElementById("workshopModalInfo");
  var workshopModalDescription = document.getElementById(
    "workshopModalDescription"
  );
  var workshopModalViewBtn = document.getElementById("workshopModalViewBtn");
  var workshopModalDownloadBtn = document.getElementById(
    "workshopModalDownloadBtn"
  );
  var workshopFilterSelect = document.getElementById("workshopFilterSelect");
  var workshopTabs = document.querySelectorAll("#workshopTabs .segment");
  var workshopType = "";
  var workshopTimeSelect = document.getElementById("workshopTimeSelect");
  var workshopModeSelect = document.getElementById("workshopModeSelect");

  var libraryOverlay = document.getElementById("libraryOverlay");
  var libraryModal = document.getElementById("libraryModal");
  var libraryModalTitle = document.getElementById("libraryModalTitle");
  var libraryModalClose = document.getElementById("libraryModalClose");
  var libraryModalImage = document.getElementById("libraryModalImage");
  var libraryModalInfo = document.getElementById("libraryModalInfo");
  var libraryModalDescription = document.getElementById(
    "libraryModalDescription"
  );
  var libraryModalViewBtn = document.getElementById("libraryModalViewBtn");
  var libraryModalOpenBtn = document.getElementById("libraryModalOpenBtn");

  function escapeHtml(str) {
    if (!str) return "";
    return String(str)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#39;");
  }

  function fixMojibake(str) {
    if (!str) return "";
    // Detect mojibake: UTF-8 bytes misinterpreted as Latin-1/Windows-1252
    // Common pattern: multi-byte sequences like Ã¢, Ã©, â˜…, â™¦ etc.
    if (
      /[\xC0-\xDF][\x80-\xBF]|[\xE0-\xEF][\x80-\xBF]{2}|[\xF0-\xF7][\x80-\xBF]{3}/.test(
        str
      )
    ) {
      try {
        var decoded = decodeURIComponent(escape(str));
        return decoded;
      } catch (e) {}
    }
    return str;
  }

  function convertBBCodeToHtml(str) {
    if (!str) return "";
    var s = escapeHtml(fixMojibake(str));
    // Headings
    s = s.replace(/\[h1\](.*?)\[\/h1\]/gi, '<h3 class="bb-h1">$1</h3>');
    s = s.replace(/\[h2\](.*?)\[\/h2\]/gi, '<h4 class="bb-h2">$1</h4>');
    s = s.replace(/\[h3\](.*?)\[\/h3\]/gi, '<h5 class="bb-h3">$1</h5>');
    // Inline formatting
    s = s.replace(/\[b\]([\s\S]*?)\[\/b\]/gi, "<strong>$1</strong>");
    s = s.replace(/\[u\]([\s\S]*?)\[\/u\]/gi, "<u>$1</u>");
    s = s.replace(/\[i\]([\s\S]*?)\[\/i\]/gi, "<em>$1</em>");
    s = s.replace(/\[strike\]([\s\S]*?)\[\/strike\]/gi, "<s>$1</s>");
    s = s.replace(
      /\[code\]([\s\S]*?)\[\/code\]/gi,
      '<code class="bb-code">$1</code>'
    );
    // Links
    s = s.replace(
      /\[url=(.*?)\]([\s\S]*?)\[\/url\]/gi,
      '<a href="$1" class="bb-link" onclick="try{window.getExternal().openUrl(this.href)}catch(e){};return false;">$2</a>'
    );
    s = s.replace(
      /\[url\](.*?)\[\/url\]/gi,
      '<a href="$1" class="bb-link" onclick="try{window.getExternal().openUrl(this.href)}catch(e){};return false;">$1</a>'
    );
    // Images
    s = s.replace(
      /\[img\](.*?)\[\/img\]/gi,
      '<img src="$1" class="bb-img" onerror="this.style.display=\'none\'">'
    );
    // Lists
    s = s.replace(/\[list\]/gi, '<ul class="bb-list">');
    s = s.replace(/\[\/list\]/gi, "</ul>");
    s = s.replace(/\[\*\]/gi, "<li>");
    // Misc
    s = s.replace(/\[hr\]/gi, '<hr class="bb-hr">');
    s = s.replace(
      /\[spoiler\]([\s\S]*?)\[\/spoiler\]/gi,
      '<span class="bb-spoiler">$1</span>'
    );
    s = s.replace(/\[noparse\]([\s\S]*?)\[\/noparse\]/gi, "$1");
    s = s.replace(
      /\[previewyoutube=(\w+)[^\]]*\][\s\S]*?\[\/previewyoutube\]/gi,
      '<a href="https://youtube.com/watch?v=$1" class="bb-link" onclick="try{window.getExternal().openUrl(this.href)}catch(e){};return false;">[YouTube Video]</a>'
    );
    // Color & size tags
    s = s.replace(
      /\[color=(#?[a-zA-Z0-9]+)\]([\s\S]*?)\[\/color\]/gi,
      '<span style="color:$1;">$2</span>'
    );
    s = s.replace(/\[size=\d+\]([\s\S]*?)\[\/size\]/gi, "$1");
    // Table tags (Steam workshop uses these sometimes)
    s = s.replace(/\[table\]/gi, '<table class="bb-table">');
    s = s.replace(/\[\/table\]/gi, "</table>");
    s = s.replace(/\[tr\]/gi, "<tr>");
    s = s.replace(/\[\/tr\]/gi, "</tr>");
    s = s.replace(/\[td\]/gi, "<td>");
    s = s.replace(/\[\/td\]/gi, "</td>");
    s = s.replace(/\[th\]/gi, "<th>");
    s = s.replace(/\[\/th\]/gi, "</th>");
    // Quote
    s = s.replace(
      /\[quote(?:=[^\]]*)?\]([\s\S]*?)\[\/quote\]/gi,
      '<blockquote class="bb-quote">$1</blockquote>'
    );
    // Strip any remaining unknown BBCode tags
    s = s.replace(
      /\[\/?(?:olist|expand|previewyoutube|sharedfile|workshop)[^\]]*\]/gi,
      ""
    );
    // Newlines
    s = s.replace(/\r?\n/g, "<br>");
    return s;
  }

  function stripBBCode(str) {
    if (!str) return "";
    return fixMojibake(str)
      .replace(/\[\/?[^\]]+\]/g, "")
      .replace(/\s+/g, " ")
      .replace(/^\s+|\s+$/g, "");
  }

  var externalBridge = null;
  function getExternal() {
    if (externalBridge) return externalBridge;
    try {
      if (
        window.chrome &&
        window.chrome.webview &&
        window.chrome.webview.hostObjects
      ) {
        var rawBridge = window.chrome.webview.hostObjects.sync.external;
        externalBridge = new Proxy(
          {},
          {
            get: function (_, name) {
              return function () {
                var args = [];
                for (var i = 0; i < arguments.length; i++)
                  args.push(arguments[i]);
                rawBridge.__request = JSON.stringify({
                  name: String(name),
                  args: args,
                });
                return rawBridge.__response;
              };
            },
          }
        );
        return externalBridge;
      }
    } catch (e) {}
    try {
      if (window.external) {
        externalBridge = window.external;
        return externalBridge;
      }
    } catch (e) {
      return null;
    }
    return null;
  }
  window.getExternal = getExternal;

  var gearBtn = document.getElementById("gearBtn");
  var launchDropdown = document.getElementById("launchDropdown");

  function setLaunchDropdownOpen(open) {
    if (!gearBtn || !launchDropdown) return;
    launchDropdown.classList.toggle("open", open);
    gearBtn.classList.toggle("open", open);
    gearBtn.setAttribute("aria-expanded", open ? "true" : "false");
  }

  if (gearBtn && launchDropdown) {
    gearBtn.onclick = function (e) {
      e.stopPropagation();
      setLaunchDropdownOpen(!launchDropdown.classList.contains("open"));
    };
    launchDropdown.onclick = function (e) {
      e.stopPropagation();
    };
  }

  document.addEventListener("click", function () {
    if (launchDropdown && launchDropdown.classList.contains("open")) {
      setLaunchDropdownOpen(false);
    }
  });

  document.addEventListener("keydown", function (e) {
    if (
      e.key === "Escape" &&
      launchDropdown &&
      launchDropdown.classList.contains("open")
    ) {
      setLaunchDropdownOpen(false);
      gearBtn.focus();
    }
  });

  try {
    var ver =
      getExternal() && getExternal().getVersion && getExternal().getVersion();
    if (ver) {
            var sv = document.getElementById("settingsVersion");
      if (sv) sv.textContent = "v" + ver;
    }
  } catch (e) {}

  try {
    var stored =
      getExternal() &&
      getExternal().readPlayerName &&
      getExternal().readPlayerName();
    if (stored && playerName) playerName.value = stored;
  } catch (e) {}

  var launchArgs = document.getElementById("settingsLaunchArgs");
  function launchArgTokens() {
    return (launchArgs.value || "")
      .replace(/["']/g, "")
      .split(/\s+/)
      .filter(Boolean);
  }
  function saveLaunchOptions() {
    var options = window.getSelectedLaunchOption();
    try {
      localStorage.setItem("trapshack_launch_options", options);
      getExternal().saveLaunchOptions(options);
    } catch (e) {}
    document.dispatchEvent(new CustomEvent("t7-options"));
  }
  launchArgs.onchange = saveLaunchOptions;

  try {
    var storedOpts = null;
    try {
      var exOpts = getExternal();
      if (exOpts && exOpts.readLaunchOptions)
        storedOpts = exOpts.readLaunchOptions();
    } catch (e) {}
    if (storedOpts === null || storedOpts === undefined) {
      try {
        storedOpts = localStorage.getItem("trapshack_launch_options");
      } catch (e) {}
    }
    if (storedOpts !== null && storedOpts !== undefined) {
      var rawParts = (storedOpts || "").split(" ");
      var parts = [];
      for (var pi = 0; pi < rawParts.length; pi++) {
        var trimmed = (rawParts[pi] || "")
          .toLowerCase()
          .replace(/^\s+|\s+$/g, "");
        if (trimmed) parts.push(trimmed);
      }
      var known = {};
      for (var i = 0; i < launchOptionCards.length; i++) {
        var optVal = (
          launchOptionCards[i].getAttribute("data-option") || ""
        ).toLowerCase();
        var legacyOptVal = (
          launchOptionCards[i].getAttribute("data-option-legacy") || ""
        ).toLowerCase();
        known[optVal] = known[legacyOptVal] = true;
        for (var j = 0; j < parts.length; j++) {
          if (optVal && (optVal === parts[j] || legacyOptVal === parts[j])) {
            launchOptionCards[i].classList.add("active");
            break;
          }
        }
      }
      launchArgs.value = parts
        .filter(function (part) {
          return !known[part];
        })
        .join(" ");
    }
  } catch (e) {}

  try {
    var ex0 = getExternal();
    if (ex0 && ex0.getGamePath) {
      var gp = ex0.getGamePath();
      if (gp) {
        var cpd = document.getElementById("currentPathDisplay");
        if (cpd) cpd.textContent = gp;
        var spd = document.getElementById("settingsPathDisplay");
        if (spd) spd.textContent = gp;
      }
    }
  } catch (e) {}

  // What shell.js builds on.
  window.T7 = {
    mode: "mp",
    icon: icon,
    escapeHtml: escapeHtml,
    showMessage: showMessage,
    formatSize: formatSize,
    setPage: setPage,
    setting: getSetting,
    setSetting: setSetting,
    filterLibrary: filterLibrary,
    library: function () {
      return modsItemsCache;
    },
    toast: function (title, body) {
      showMessage(title, body);
    },
    launching: function () {},
  };

  window.getPlayerName = function () {
    if (!playerName) return "";
    return (playerName.value || "").replace(/^\s+|\s+$/g, "");
  };

  (function () {
    var saveTimer = null;
    function saveName() {
      var name = (playerName.value || "").replace(/^\s+|\s+$/g, "");
      if (name) {
        try {
          getExternal().savePlayerName(name);
        } catch (e) {}
      }
    }
    if (playerName) {
      playerName.addEventListener("input", function () {
        if (saveTimer) clearTimeout(saveTimer);
        saveTimer = setTimeout(saveName, 500);
      });
      playerName.addEventListener("blur", function () {
        if (saveTimer) {
          clearTimeout(saveTimer);
          saveTimer = null;
        }
        saveName();
      });
    }
  })();

  window.getSelectedLaunchOption = function () {
    var selected = [];
    for (var i = 0; i < launchOptionCards.length; i++) {
      if (launchOptionCards[i].classList.contains("active")) {
        var opt = launchOptionCards[i].getAttribute("data-option") || "";
        if (opt) selected.push(opt);
      }
    }
    return selected.concat(launchArgTokens()).join(" ");
  };

  for (var oi = 0; oi < launchOptionCards.length; oi++) {
    (function (card) {
      card.onclick = function (e) {
        e.stopPropagation();
        card.classList.toggle("active");
        saveLaunchOptions();
      };
    })(launchOptionCards[oi]);
  }

  var navBtns = document.querySelectorAll(".nav-btn");
  var pages = document.querySelectorAll(".page");
  var activePage = "main";
  function setPage(targetPage) {
    activePage = targetPage;
    for (var j = 0; j < navBtns.length; j++) {
      navBtns[j].classList.remove("active");
      if (navBtns[j].getAttribute("data-page") === targetPage)
        navBtns[j].classList.add("active");
    }
    for (var k = 0; k < pages.length; k++) {
      pages[k].classList.remove("active");
    }
    document.dispatchEvent(new CustomEvent("t7-page", { detail: targetPage }));
    var targetEl = document.getElementById(targetPage + "Page");
    if (targetEl) targetEl.classList.add("active");

    if (targetPage === "library") {
      if (!modsInitialized) refreshModsGrid();
    }

    if (
      targetPage === "workshop" &&
      workshopBrowseItems.length === 0 &&
      !workshopBrowseLoading
    ) {
      try {
        var exP = getExternal();
        if (exP && exP.workshopGetBrowseState) {
          var stateJson = exP.workshopGetBrowseState();
          if (stateJson) {
            var state =
              typeof stateJson === "string" ? JSON.parse(stateJson) : stateJson;
            if (state && Array.isArray(state.items) && state.items.length > 0) {
              workshopBrowseItems = state.items;
              workshopBrowseMode = state.mode || "browse";
              workshopBrowseSearchTerm =
                workshopBrowseMode === "search" ? state.query || "" : "";
              workshopBrowseError = state.error || "";
              renderWorkshopBrowse();
            }
          }
        }
      } catch (e) {}
      loadWorkshopBrowse(1);
    }
  }

  for (var ni = 0; ni < navBtns.length; ni++) {
    (function (btn) {
      btn.onclick = function () {
        setPage(btn.getAttribute("data-page"));
      };
    })(navBtns[ni]);
  }

  function formatSize(bytes) {
    if (bytes > 1073741824) return (bytes / 1073741824).toFixed(2) + " GB";
    if (bytes > 1048576) return (bytes / 1048576).toFixed(1) + " MB";
    if (bytes > 1024) return (bytes / 1024).toFixed(0) + " KB";
    return bytes + " B";
  }

  function lookupMissingSizes(items, onResult) {
    var ex = getExternal();
    if (!ex || !ex.workshopGetSize) return;
    var pending = [];
    for (var i = 0; i < items.length; i++) {
      if (!(parseInt(items[i].file_size, 10) > 0)) pending.push(items[i]);
    }
    var tries = 0;
    function poll() {
      var still = [];
      for (var j = 0; j < pending.length; j++) {
        var result = "";
        try {
          result = String(ex.workshopGetSize(String(pending[j].id)) || "");
        } catch (e) {}
        if (result === "") {
          still.push(pending[j]);
        } else {
          pending[j].file_size = parseInt(result, 10) || 0;
          onResult(pending[j]);
        }
      }
      pending = still;
      if (pending.length === 0) return;
      if (++tries < 30) {
        setTimeout(poll, 700);
      } else {
        for (var k = 0; k < pending.length; k++) onResult(pending[k]);
      }
    }
    if (pending.length > 0) poll();
  }

  function showMessage(title, body) {
    var pop = document.getElementById("messagePopup");
    if (!pop) return;
    var t = document.getElementById("messagePopupTitle");
    var b = document.getElementById("messagePopupBody");
    if (t) t.textContent = title || "Message";
    if (b) b.textContent = body || "";
    pop.classList.add("active");
  }

  function showConfirm(title, body, onConfirm, confirmLabel) {
    var popup = document.getElementById("confirmPopup");
    if (!popup) return;
    var t = document.getElementById("confirmPopupTitle");
    var b = document.getElementById("confirmPopupBody");
    if (t) t.textContent = title || "Confirm";
    if (b) b.innerHTML = body || "";
    document.getElementById("confirmPopupConfirm").textContent =
      confirmLabel || "Confirm";
    popup.classList.add("active");
    var done = false;
    function close() {
      if (done) return;
      done = true;
      popup.classList.remove("active");
    }
    document.getElementById("confirmPopupCancel").onclick = function () {
      close();
    };
    document.getElementById("confirmPopupConfirm").onclick = function () {
      close();
      if (typeof onConfirm === "function") onConfirm();
    };
    var cClose = popup.querySelector(".popup-close");
    if (cClose) cClose.onclick = close;
    popup.onclick = function (e) {
      if (e.target === popup) close();
    };
  }

  function hideMessagePopup() {
    var pop = document.getElementById("messagePopup");
    if (pop) pop.classList.remove("active");
  }

  document.getElementById("messagePopupOk").onclick = hideMessagePopup;
  document.getElementById("messagePopup").onclick = function (e) {
    if (e.target === document.getElementById("messagePopup"))
      hideMessagePopup();
  };
  var msgClose = document.querySelector("#messagePopup .popup-close");
  if (msgClose) msgClose.onclick = hideMessagePopup;

  function showProgress(message, percent, details) {
    var text = message || "";
    if (details) text += ". " + details;
    progressInfo.textContent = text;
    var pf = document.getElementById("progressFill");
    if (percent <= 0) {
      if (pf && !pf.classList.contains("indeterminate"))
        pf.classList.add("indeterminate");
      progressPercent.textContent = "";
    } else {
      if (pf && pf.classList.contains("indeterminate")) {
        pf.classList.remove("indeterminate");
        pf.style.transform = "";
      }
      progressFill.style.width = percent + "%";
      progressPercent.textContent = percent.toFixed(1) + "%";
    }
    progressFooter.classList.add("active");
  }

  function hideProgress() {
    progressFooter.classList.remove("active");
  }

  function cancelWorkshopPoll() {
    if (_workshopBrowsePollInterval) {
      clearInterval(_workshopBrowsePollInterval);
      _workshopBrowsePollInterval = null;
    }
    workshopBrowseLoading = false;
  }

  function getWorkshopBrowseState() {
    try {
      var ex = getExternal();
      if (!ex || !ex.workshopGetBrowseState) return null;
      var stateJson = ex.workshopGetBrowseState();
      if (!stateJson) return null;
      var state =
        typeof stateJson === "string" ? JSON.parse(stateJson) : stateJson;
      if (!state || !Array.isArray(state.items)) return null;
      return state;
    } catch (e) {
      return null;
    }
  }

  function syncWorkshopBrowseState(state) {
    if (!state) return;
    workshopBrowseLoading = !!state.loading;
    workshopBrowseMode = state.mode || "browse";
    workshopBrowseSearchTerm =
      workshopBrowseMode === "search" ? state.query || "" : "";
    workshopBrowseError = state.error || "";
    workshopBrowseSource = state.source || "none";
    workshopBrowseItems = Array.isArray(state.items) ? state.items : [];
  }

  // What Steam has to sort; the rest is sorted here.
  function workshopBrowseSort() {
    var sort = workshopFilterSelect.value;
    if (sort === "trend") return "trend" + workshopTimeSelect.value;
    return sort === "mostsubs" || sort === "rating" ? "mostsubs" : "mostrecent";
  }
  function workshopSection() {
    return workshopType === "collections" ? "collections" : "";
  }
  function workshopRequest() {
    return workshopSection() + ":" + workshopBrowseSort();
  }

  function loadWorkshopBrowse(page) {
    cancelWorkshopPoll();
    if (workshopBrowseFetchedSort !== workshopRequest())
      workshopBrowseItems = [];
    workshopBrowseFetchedSort = workshopRequest();
    workshopBrowseLoading = true;
    workshopBrowseMode = "browse";
    workshopBrowseError = "";
    workshopBrowseSource = "none";
    workshopBrowseCurrentPage = page || 1;
    workshopBrowseSearchTerm = "";
    if (workshopBrowseItems.length === 0) showWorkshopLoading();
    try {
      var ex = getExternal();
      if (ex && ex.workshopBrowse) {
        ex.workshopBrowse(
          workshopBrowseCurrentPage,
          workshopBrowseSort(),
          workshopSection()
        );
        pollWorkshopBrowseResults();
      } else {
        workshopBrowseLoading = false;
        showWorkshopEmpty("The Workshop could not be opened.");
      }
    } catch (e) {
      workshopBrowseLoading = false;
      showWorkshopEmpty("The Workshop could not be opened.");
    }
  }

  function loadWorkshopSearch(query) {
    if (!query || !query.replace(/^\s+|\s+$/g, "")) return;
    var normalizedQuery = query.replace(/^\s+|\s+$/g, "");
    cancelWorkshopPoll();
    workshopBrowseLoading = true;
    workshopBrowseMode = "search";
    workshopBrowseError = "";
    workshopBrowseSource = "none";
    workshopBrowseSearchTerm = normalizedQuery;
    workshopBrowseCurrentPage = 1;
    showWorkshopLoading();
    try {
      var ex = getExternal();
      if (ex && ex.workshopSearch) {
        ex.workshopSearch(normalizedQuery);
        pollWorkshopBrowseResults();
      } else {
        workshopBrowseLoading = false;
        showWorkshopEmpty("The search could not be started.");
      }
    } catch (e) {
      workshopBrowseLoading = false;
      showWorkshopEmpty("The search could not be started.");
    }
  }

  function pollWorkshopBrowseResults() {
    if (_workshopBrowsePollInterval) {
      clearInterval(_workshopBrowsePollInterval);
      _workshopBrowsePollInterval = null;
    }
    var pollCount = 0;
    var maxPolls = 400;
    var lastRenderKey = "";

    var pollInterval = setInterval(function () {
      pollCount++;
      _workshopBrowsePollInterval = pollInterval;

      var state = getWorkshopBrowseState();
      if (state) {
        syncWorkshopBrowseState(state);

        var renderKey = [
          state.requestToken || 0,
          workshopBrowseLoading ? 1 : 0,
          workshopBrowseMode,
          workshopBrowseSearchTerm,
          workshopBrowseSource,
          workshopBrowseError,
          workshopBrowseItems.length,
        ].join("|");

        if (renderKey !== lastRenderKey) {
          lastRenderKey = renderKey;
          if (workshopBrowseItems.length > 0 || !workshopBrowseLoading) {
            renderWorkshopBrowse();
          }
        }

        if (!workshopBrowseLoading) {
          clearInterval(pollInterval);
          _workshopBrowsePollInterval = null;
          renderWorkshopBrowse();
          return;
        }
      }

      if (pollCount > maxPolls) {
        clearInterval(pollInterval);
        _workshopBrowsePollInterval = null;
        workshopBrowseLoading = false;
        workshopBrowseError = "The Workshop is taking too long to answer.";
        if (workshopBrowseItems.length > 0) renderWorkshopBrowse();
        else showWorkshopEmpty(workshopBrowseError);
      }
    }, 100);

    _workshopBrowsePollInterval = pollInterval;
  }

  function showWorkshopLoading() {
    workshopBrowsePagination.style.visibility = "hidden";
    var card = '<div class="card ws-card is-loading"></div>';
    workshopBrowseGrid.innerHTML = new Array(9).join(card);
  }

  // What the button under an empty page does.
  var EMPTY_ACTIONS = {
    "Try Again": function () {
      if (activePage === "library") refreshModsGrid();
      else searchWorkshop();
    },
    "Browse Workshop": function () {
      setPage("workshop");
    },
    "Show Everything": function () {
      if (activePage === "library") filterLibrary("");
      else workshopBrowseRefreshBtn.click();
    },
  };
  function emptyState(name, message, action) {
    return (
      '<div class="empty-state">' + icon(name) + "<div>" +
      escapeHtml(message) + "</div>" +
      (action
        ? '<button type="button" class="btn btn-primary">' + action + "</button>"
        : "") +
      "</div>"
    );
  }
  document.addEventListener("click", function (e) {
    var act = e.target.closest(".empty-state .btn");
    if (act) EMPTY_ACTIONS[act.textContent]();
  });

  // Maps the game can start with: Zombies and Multiplayer ones on this PC.
  function canPlay(item) {
    return !!(
      item &&
      itemType(item) === "map" &&
      /^(zm|mp)_/.test(item.internalName || "")
    );
  }
  function playItem(item) {
    window.T7.playMap(item.internalName, true);
  }

  function showWorkshopEmpty(message) {
    var searched = !workshopBrowseError && workshopSearchInput.value.trim();
    workshopBrowseGrid.innerHTML = emptyState(
      searched ? "search" : "box",
      message,
      searched ? "Show Everything" : "Try Again"
    );
    workshopBrowsePagination.style.visibility = "hidden";
  }

  // Page buttons shared by the Workshop and the Library.
  function showPager(node, page, size, total, go) {
    var pages = Math.ceil(total / size) || 1;
    node.innerHTML = "";
    function add(label, target, className, name) {
      var button = document.createElement("button");
      button.type = "button";
      if (className) button.className = className;
      button.innerHTML = label;
      button.disabled = target < 1 || target > pages;
      if (name) button.setAttribute("aria-label", name);
      button.onclick = function () {
        if (target !== page) go(target);
      };
      node.appendChild(button);
    }
    function gap() {
      var dots = document.createElement("span");
      dots.className = "page-ellipsis";
      dots.textContent = "...";
      node.appendChild(dots);
    }
    add(icon("prev"), page - 1, "", "Previous page");
    var first = Math.max(1, Math.min(page - 2, pages - 4));
    var last = Math.min(pages, first + 4);
    if (first > 1) add("1", 1);
    if (first > 2) gap();
    for (var p = first; p <= last; p++)
      add(String(p), p, p === page ? "page-active" : "");
    if (last < pages - 1) gap();
    if (last < pages) add(String(pages), pages);
    add(icon("next"), page + 1, "", "Next page");
    var info = document.createElement("span");
    info.className = "page-info";
    info.textContent =
      "Showing " + ((page - 1) * size + 1) + "\u2013" +
      Math.min(page * size, total) + " of " + total + " results";
    node.appendChild(info);
    node.style.display = "";
    node.style.visibility = "";
  }

  function shortSize(bytes) {
    return bytes > 1073741824
      ? (bytes / 1073741824).toFixed(1) + " GB"
      : Math.max(1, Math.round(bytes / 1048576)) + " MB";
  }
  function starText(item) {
    var stars = parseInt(item.starRating, 10) || 0;
    return stars > 0 ? stars + ".0" : "New";
  }
  function itemKind(item) {
    if (item.children) return "Collection";
    return (item.tags || []).indexOf("Map") !== -1 ? "Map" : "Mod";
  }
  var KIND_ICONS = { Map: "map", Mod: "wrench", Collection: "layers" };

  function renderWorkshopBrowse() {
    workshopBrowseGrid.innerHTML = "";
    var nonArchive = [];
    for (var ai = 0; ai < workshopBrowseItems.length; ai++) {
      var item = workshopBrowseItems[ai];
      if (
        item.title &&
        (item.title.indexOf("**ARCHIVE**") !== -1 ||
          item.title.indexOf("ARCHIVE") === 0)
      )
        continue;
      if (
        item.description &&
        item.description.indexOf("THIS MAP IS AN ARCHIVE") !== -1
      )
        continue;
      nonArchive.push(item);
    }

    var filteredItems = nonArchive;
    if (
      workshopBrowseMode !== "search" &&
      workshopBrowseSearchTerm.length > 0
    ) {
      var term = workshopBrowseSearchTerm
        .toLowerCase()
        .replace(/^\s+|\s+$/g, "");
      var searched = [];
      for (var si = 0; si < nonArchive.length; si++) {
        var it = nonArchive[si];
        var titleMatch =
          it.title && it.title.toLowerCase().indexOf(term) !== -1;
        var descMatch =
          it.description && it.description.toLowerCase().indexOf(term) !== -1;
        var idMatch = it.id && String(it.id).toLowerCase().indexOf(term) !== -1;
        if (titleMatch || descMatch || idMatch) searched.push(it);
      }
      filteredItems = searched;
    }

    var typeFilter = workshopSection() ? "" : workshopType;
    var modeFilter = workshopModeSelect ? workshopModeSelect.value : "";
    if (typeFilter || modeFilter) {
      filteredItems = filteredItems.filter(function (item) {
        var tags = item.tags || [];
        return (
          (!typeFilter || tags.indexOf(typeFilter) !== -1) &&
          (!modeFilter || tags.indexOf(modeFilter) !== -1)
        );
      });
    }

    var sortMode = workshopFilterSelect
      ? workshopFilterSelect.value
      : "mostrecent";
    if (sortMode === "mostsubs") {
      filteredItems = filteredItems.slice(0).sort(function (a, b) {
        return (parseInt(b.subs, 10) || 0) - (parseInt(a.subs, 10) || 0);
      });
    } else if (sortMode === "rating") {
      filteredItems = filteredItems.slice(0).sort(function (a, b) {
        var rA = parseInt(a.starRating, 10) || 0;
        var rB = parseInt(b.starRating, 10) || 0;
        if (rB !== rA) return rB - rA;
        return (parseInt(b.subs, 10) || 0) - (parseInt(a.subs, 10) || 0);
      });
    } else if (sortMode === "oldest") {
      filteredItems = filteredItems.slice(0).reverse();
    } else if (sortMode === "alphabetical") {
      filteredItems = filteredItems.slice(0).sort(function (a, b) {
        var ta = (a.title || "").toLowerCase();
        var tb = (b.title || "").toLowerCase();
        return ta < tb ? -1 : ta > tb ? 1 : 0;
      });
    }

    if (!filteredItems || filteredItems.length === 0) {
      if (workshopBrowseError) {
        showWorkshopEmpty(workshopBrowseError);
        return;
      }
      showWorkshopEmpty(
        workshopSearchInput.value.trim()
          ? "Nothing on the Workshop matches your search."
          : "The Workshop sent nothing back. Check your internet connection."
      );
      return;
    }

    var totalPages =
      Math.ceil(filteredItems.length / workshopBrowseItemsPerPage) || 1;
    if (workshopBrowseCurrentPage < 1) workshopBrowseCurrentPage = 1;
    if (workshopBrowseCurrentPage > totalPages)
      workshopBrowseCurrentPage = totalPages;

    var start = (workshopBrowseCurrentPage - 1) * workshopBrowseItemsPerPage;
    var end = Math.min(
      start + workshopBrowseItemsPerPage,
      filteredItems.length
    );

    for (var i = start; i < end; i++) {
      var it = filteredItems[i];
      var card = document.createElement("div");
      card.className = "card ws-card";
      card.tabIndex = 0;
      card.setAttribute("data-workshop-id", it.id);
      var kind = itemKind(it);
      var size = parseInt(it.file_size, 10) || 0;
      var count = parseInt(it.downloads, 10) || parseInt(it.subs, 10) || 0;
      var installed = it.children ? null : findLibraryItem(it.id);
      var ready = installed && !installed.needsUpdate;
      var playable = ready && canPlay(installed);
      var action = playable
        ? "Play"
        : ready
        ? "Installed"
        : installed
          ? "Update"
          : it.children
            ? "Download collection"
            : "Download";
      card.innerHTML =
        '<div class="card-image">' +
        (it.imageUrl
          ? '<img src="' + escapeHtml(it.imageUrl) +
            '" alt="" loading="lazy" decoding="async">'
          : '<div class="no-image">' + icon("box") + "</div>") +
        '</div><span class="card-badge">' + icon("steam") + "</span>" +
        '<div class="card-body"><h3>' + escapeHtml(it.title || "Untitled") +
        '</h3><div class="card-meta">' + icon(KIND_ICONS[kind]) + "<span>" +
        kind + "</span>" +
        (it.creator
          ? '<span class="by">by ' + escapeHtml(fixMojibake(it.creator)) + "</span>"
          : "") +
        '</div><div class="card-stats"><span title="Rating">' + icon("star") +
        starText(it) + "</span>" +
        (it.children
          ? ""
          : '<span title="Subscribers">' + icon("download") +
            count.toLocaleString() + "</span>") +
        (it.children
          ? "<span>" + icon("box") + it.children.length + " items</span>"
          : '<span title="Size">' + icon("drive") + '<b data-size-id="' +
            escapeHtml(it.id) + '" style="font-weight:inherit">' +
            (size > 0 ? shortSize(size) : "\u2013") + "</b></span>") +
        '</div><button type="button" class="btn btn-primary card-get' +
        (playable ? " is-playable" : ready ? " is-installed" : "") +
        '" title="' + action +
        '" aria-label="' + action + " " + escapeHtml(it.title) + '">' +
        icon(playable ? "play" : ready ? "check" : installed ? "sync" : "download") +
        "</button></div>";
      var cardImg = card.querySelector("img");
      if (cardImg)
        cardImg.onerror = function () {
          this.parentNode.innerHTML =
            '<div class="no-image">' + icon("box") + "</div>";
        };
      workshopBrowseGrid.appendChild(card);
    }

    lookupMissingSizes(
      filteredItems.slice(start, end).filter(function (item) {
        return !item.children;
      }),
      function (item) {
        var label = workshopBrowseGrid.querySelector(
          '[data-size-id="' + item.id + '"]'
        );
        if (label && parseInt(item.file_size, 10) > 0)
          label.textContent = shortSize(item.file_size);
      }
    );

    showPager(
      workshopBrowsePagination,
      workshopBrowseCurrentPage,
      workshopBrowseItemsPerPage,
      filteredItems.length,
      function (target) {
        workshopBrowseCurrentPage = target;
        renderWorkshopBrowse();
        workshopBrowseGrid.parentNode.scrollTop = 0;
      }
    );
  }

  function infoBox(label, value) {
    return (
      '<div class="workshop-modal-info-item"><div class="workshop-modal-info-label">' +
      label + '</div><div class="workshop-modal-info-value">' +
      escapeHtml(value) + "</div></div>"
    );
  }

  function showWorkshopModal(item) {
    if (!item) return;
    workshopModalTitle.textContent = item.title || "Untitled";
    if (item.imageUrl) {
      workshopModalImage.innerHTML =
        '<img src="' + escapeHtml(item.imageUrl) + '" alt="">';
      var mImg = workshopModalImage.querySelector("img");
      if (mImg) {
        mImg.onerror = function () {
          this.onerror = null;
          workshopModalImage.innerHTML =
            '<div class="no-image">' + icon("box") + "</div>";
        };
      }
    } else {
      workshopModalImage.innerHTML =
        '<div class="no-image">' + icon("box") + "</div>";
    }

    var modalRatingHtml =
      '<span style="color:#85858e;">N/A</span>';
    var mSr = parseInt(item.starRating, 10) || 0;
    if (mSr > 0) {
      var mStars = "";
      for (var ms = 0; ms < mSr; ms++) mStars += "\u2605";
      for (var ms = mSr; ms < 5; ms++) mStars += "\u2606";
      modalRatingHtml =
        '<span class="stars">' +
        mStars +
        " (" +
        mSr +
        "/5)</span>";
    } else {
      modalRatingHtml =
        '<span style="color:#85858e;">Not enough ratings</span>';
    }

    var modalSubsHtml = "";
    var mSubs = parseInt(item.subs, 10) || 0;
    var mFavs = parseInt(item.favorites, 10) || 0;
    if (mSubs > 0 || mFavs > 0) {
      modalSubsHtml =
        '<div class="workshop-modal-info-item">' +
        '<div class="workshop-modal-info-label">Popularity</div>' +
        '<div class="workshop-modal-info-value">' +
        (mSubs > 0 ? mSubs.toLocaleString() + " subscribers" : "") +
        (mSubs > 0 && mFavs > 0 ? ", " : "") +
        (mFavs > 0 ? mFavs.toLocaleString() + " favorites" : "") +
        "</div></div>";
    }

    var mSize = parseInt(item.file_size, 10) || 0;
    var modalSizeHtml =
      '<div class="workshop-modal-info-item">' +
      '<div class="workshop-modal-info-label">Size</div>' +
      '<div class="workshop-modal-info-value" data-size-id="' +
      escapeHtml(item.id) +
      '">' +
      (mSize > 0 ? formatSize(mSize) : "Checking...") +
      "</div></div>";

    workshopModalInfo.innerHTML =
      '<div class="workshop-modal-info-item">' +
      '<div class="workshop-modal-info-label">Workshop ID</div>' +
      '<div class="workshop-modal-info-value" style="">' +
      escapeHtml(item.id || "N/A") +
      "</div>" +
      "</div>" +
      '<div class="workshop-modal-info-item">' +
      '<div class="workshop-modal-info-label">Rating</div>' +
      '<div class="workshop-modal-info-value">' +
      modalRatingHtml +
      "</div>" +
      "</div>" +
      modalSubsHtml +
      (item.creator ? infoBox("Creator", fixMojibake(item.creator)) : "") +
      (item.children
        ? infoBox("Contains", item.children.length + " maps and mods")
        : modalSizeHtml);

    workshopModalDescription.innerHTML = convertBBCodeToHtml(
      item.description || "No description available."
    );
    workshopModalViewBtn.onclick = function () {
      try {
        getExternal().openUrl(
          "https://steamcommunity.com/sharedfiles/filedetails/?id=" + item.id
        );
      } catch (e) {}
    };
    // The same as on the card of this item.
    var mine = item.children ? null : findLibraryItem(item.id);
    var ready = !!mine && !mine.needsUpdate;
    var playable = ready && canPlay(mine);
    workshopModalDownloadBtn.textContent = playable
      ? "Play"
      : ready
        ? "Installed"
        : mine
          ? "Update"
          : "Download";
    workshopModalDownloadBtn.disabled = ready && !playable;
    workshopModalDownloadBtn.onclick = function () {
      hideWorkshopModal();
      if (playable) playItem(mine);
      else downloadFromWorkshop(item);
    };
    workshopOverlay.classList.add("active");
    workshopModal.classList.add("active");
    if (!(mSize > 0) && !item.children) {
      lookupMissingSizes([item], function () {
        var label = workshopModalInfo.querySelector(
          '[data-size-id="' + item.id + '"]'
        );
        if (label)
          label.textContent =
            parseInt(item.file_size, 10) > 0
              ? formatSize(item.file_size)
              : "Unknown";
      });
    }
  }

  function hideWorkshopModal() {
    workshopOverlay.classList.remove("active");
    workshopModal.classList.remove("active");
  }

  if (workshopModalClose) workshopModalClose.onclick = hideWorkshopModal;
  if (workshopOverlay) workshopOverlay.onclick = hideWorkshopModal;
  if (workshopModal)
    workshopModal.onclick = function (e) {
      e.stopPropagation();
    };

  function showLibraryModModal(item) {
    if (!item) return;
    libraryModalTitle.textContent = item.name || item.folder || "Untitled";

    if (item.image && String(item.image).length > 0) {
      libraryModalImage.innerHTML =
        '<img src="' + escapeHtml(item.image) + '" alt="">';
      var mImg = libraryModalImage.querySelector("img");
      if (mImg) {
        mImg.onerror = function () {
          this.onerror = null;
          libraryModalImage.innerHTML =
            '<div class="no-image">' + icon("box") + "</div>";
        };
      }
    } else {
      libraryModalImage.innerHTML =
        '<div class="no-image">' + icon("box") + "</div>";
    }

    var modalRatingHtml = "";
    var mSr = parseInt(item.starRating, 10) || 0;
    if (mSr > 0) {
      var mStars = "";
      for (var ms = 0; ms < mSr; ms++) mStars += "\u2605";
      for (var ms = mSr; ms < 5; ms++) mStars += "\u2606";
      modalRatingHtml =
        '<div class="workshop-modal-info-item">' +
        '<div class="workshop-modal-info-label">Rating</div>' +
        '<div class="workshop-modal-info-value"><span class="stars">' +
        mStars +
        " (" +
        mSr +
        "/5)</span></div></div>";
    }

    var modalSubsHtml = "";
    var mSubs = parseInt(item.subs, 10) || 0;
    if (mSubs > 0) {
      modalSubsHtml =
        '<div class="workshop-modal-info-item">' +
        '<div class="workshop-modal-info-label">Subscribers</div>' +
        '<div class="workshop-modal-info-value">' +
        mSubs.toLocaleString() +
        "</div></div>";
    }

    var modalSizeHtml = "";
    var lSz = parseInt(item.localSize, 10) || 0;
    var aSz = parseInt(item.file_size, 10) || 0;
    var mSize = lSz > 0 ? lSz : aSz;
    if (mSize > 0) {
      var sStr = formatSize(mSize);
      modalSizeHtml =
        '<div class="workshop-modal-info-item">' +
        '<div class="workshop-modal-info-label">Size</div>' +
        '<div class="workshop-modal-info-value">' +
        sStr +
        "</div></div>";
    }

    var modalTypeHtml =
      '<div class="workshop-modal-info-item">' +
      '<div class="workshop-modal-info-label">Type</div>' +
      '<div class="workshop-modal-info-value">' +
      escapeHtml(
        (item.type || "mod") + (item.source === "steam" ? " from Steam" : "")
      ) +
      "</div></div>";

    libraryModalInfo.innerHTML =
      (item.id
        ? '<div class="workshop-modal-info-item">' +
          '<div class="workshop-modal-info-label">Workshop ID</div>' +
          '<div class="workshop-modal-info-value" style="">' +
          escapeHtml(String(item.id)) +
          "</div></div>"
        : "") +
      modalTypeHtml +
      modalRatingHtml +
      modalSubsHtml +
      modalSizeHtml;

    libraryModalDescription.innerHTML = convertBBCodeToHtml(
      item.description || "No description available."
    );

    if (item.id && String(item.id).length > 0) {
      libraryModalViewBtn.style.display = "";
      libraryModalViewBtn.onclick = function () {
        try {
          getExternal().openUrl(
            "https://steamcommunity.com/sharedfiles/filedetails/?id=" + item.id
          );
        } catch (e) {}
      };
    } else {
      libraryModalViewBtn.style.display = "none";
    }

    var playBtn = document.getElementById("libraryModalPlayBtn");
    playBtn.style.display = canPlay(item) ? "" : "none";
    playBtn.onclick = function () {
      hideLibraryModal();
      playItem(item);
    };
    libraryModalOpenBtn.onclick = function () {
      if (item.path) {
        try {
          getExternal().openFolder(item.path);
        } catch (e) {}
      }
    };
    if (!item.path) libraryModalOpenBtn.style.display = "none";
    else libraryModalOpenBtn.style.display = "";

    libraryOverlay.classList.add("active");
    libraryModal.classList.add("active");
  }

  function hideLibraryModal() {
    libraryOverlay.classList.remove("active");
    libraryModal.classList.remove("active");
  }

  if (libraryModalClose) libraryModalClose.onclick = hideLibraryModal;
  if (libraryOverlay) libraryOverlay.onclick = hideLibraryModal;
  if (libraryModal)
    libraryModal.onclick = function (e) {
      e.stopPropagation();
    };

  function showWorkshopFilters() {
    workshopTimeSelect.disabled = workshopFilterSelect.value !== "trend";
    workshopTimeSelect.parentNode.title = workshopTimeSelect.disabled
      ? "The time only counts for Most Popular."
      : "";
    for (var i = 0; i < workshopTabs.length; i++) {
      var chosen = workshopTabs[i].getAttribute("data-type") === workshopType;
      workshopTabs[i].classList.toggle("active", chosen);
      workshopTabs[i].setAttribute("aria-pressed", String(chosen));
    }
  }
  function applyWorkshopFilters() {
    workshopBrowseCurrentPage = 1;
    showWorkshopFilters();
    if (
      workshopBrowseFetchedSort !== workshopRequest() &&
      (workshopBrowseMode === "browse" || workshopSection())
    ) {
      loadWorkshopBrowse(1);
      return;
    }
    renderWorkshopBrowse();
  }
  [workshopFilterSelect, workshopTimeSelect, workshopModeSelect].forEach(
    function (select) {
      select.onchange = applyWorkshopFilters;
    }
  );
  for (var wt = 0; wt < workshopTabs.length; wt++) {
    workshopTabs[wt].onclick = function () {
      workshopType = this.getAttribute("data-type");
      applyWorkshopFilters();
    };
  }
  showWorkshopFilters();

  function searchWorkshop() {
    var text = workshopSearchInput.value.trim();
    workshopBrowseCurrentPage = 1;
    if (workshopSection()) {
      // Steam's search covers single items, so collections are searched here.
      workshopBrowseSearchTerm = text;
      renderWorkshopBrowse();
    } else if (text) {
      loadWorkshopSearch(text);
    } else {
      loadWorkshopBrowse(1);
    }
  }
  workshopSearchInput.onkeydown = function (e) {
    if (e.key === "Enter") searchWorkshop();
  };
  workshopSearchInput.oninput = function () {
    if (!workshopSearchInput.value && workshopBrowseMode === "search")
      searchWorkshop();
  };
  workshopId.onkeydown = function (e) {
    if (e.key === "Enter") workshopDownloadBtn.click();
  };
  workshopBrowseRefreshBtn.onclick = function () {
    workshopSearchInput.value = "";
    loadWorkshopBrowse(1);
  };

  function openWorkshopCard(target, download) {
    var card = target.closest(".ws-card[data-workshop-id]");
    if (!card) return;
    var id = card.getAttribute("data-workshop-id");
    var item = workshopBrowseItems.find(function (entry) {
      return String(entry.id) === id;
    });
    if (!item) return;
    var mine = item.children ? null : findLibraryItem(item.id);
    if (!download) showWorkshopModal(item);
    else if (canPlay(mine) && !mine.needsUpdate) playItem(mine);
    else downloadFromWorkshop(item);
  }
  workshopBrowseGrid.addEventListener("click", function (e) {
    openWorkshopCard(e.target, !!e.target.closest(".card-get"));
  });
  workshopBrowseGrid.addEventListener("keydown", function (e) {
    if (e.key === "Enter" && e.target.classList.contains("ws-card"))
      openWorkshopCard(e.target, false);
  });

  function downloadFromWorkshop(item) {
    if (!item.children) {
      startWorkshopDownload(item.id, item.title);
      return;
    }
    var missing = item.children.filter(function (id) {
      return !findLibraryItem(id);
    });
    if (!missing.length) {
      showMessage("Collection", "You already have everything in this collection.");
      return;
    }
    if (window._workshopPollInterval || workshopQueue) {
      showMessage("Collection", "Wait for the running download or stop it first.");
      return;
    }
    showConfirm(
      "Download collection",
      "<strong>" + escapeHtml(item.title) + "</strong> has " +
        item.children.length + " items, " + missing.length +
        " of them are not installed yet. Download them one after another?",
      function () {
        runWorkshopQueue(missing, false);
      },
      "Download"
    );
  }

  // Downloads or updates several items one after another.
  var workshopQueue = false;
  function runWorkshopQueue(ids, update, finished) {
    var ex = getExternal();
    var next = 0;
    workshopQueue = true;
    window._workshopCanceled = false;
    window._lastWorkshopTerminalState = "";
    workshopProgress.style.display = "block";
    workshopDownloadBtn.disabled = true;
    function step() {
      if (next >= ids.length || window._workshopCanceled) {
        workshopQueue = false;
        workshopDownloadBtn.disabled = false;
        setTimeout(refreshModsGrid, 500);
        if (finished) finished();
        return;
      }
      var id = String(ids[next++]);
      var result = "";
      try {
        result = String(
          (update ? ex.workshopUpdate(id) : ex.workshopDownload(id)) || ""
        );
      } catch (e) {}
      if (result.indexOf("Error:") === 0) {
        setTimeout(step, 300);
        return;
      }
      var wait = setInterval(function () {
        if (window._workshopCanceled) {
          clearInterval(wait);
          step();
          return;
        }
        pollWorkshopStatus();
        try {
          var message = JSON.parse(ex.workshopGetStatus()).message || "";
          if (!/Done|Error|Already installed/.test(message)) return;
          clearInterval(wait);
          setTimeout(step, 300);
        } catch (e) {}
      }, 500);
    }
    step();
  }

  function stopWorkshopDownloadCompletely() {
    window._workshopCanceled = true;
    try {
      var ex = getExternal();
      if (ex && ex.workshopCancelDownload) ex.workshopCancelDownload();
    } catch (e) {}
    if (window._workshopPollInterval) {
      clearInterval(window._workshopPollInterval);
      window._workshopPollInterval = null;
    }
    window._workshopIsPaused = false;
    var pauseBtn = document.getElementById("workshopProgressPause");
    var pauseFooter = document.getElementById("progressPause");
    if (pauseBtn) {
      pauseBtn.innerHTML = icon("pause");
      pauseBtn.title = "Pause";
    }
    if (pauseFooter) {
      pauseFooter.innerHTML = icon("pause");
      pauseFooter.title = "Pause";
    }
    workshopDownloadBtn.disabled = false;
    workshopProgress.style.display = "none";
    var msgEl = document.getElementById("workshopStatusMessage");
    if (msgEl) {
      msgEl.textContent = "";
      msgEl.style.color = "";
    }
    var detEl = document.getElementById("workshopStatusDetails");
    if (detEl) detEl.textContent = "";
    var pctEl = document.getElementById("workshopProgressPercent");
    if (pctEl) pctEl.textContent = "";
    workshopProgressFill.style.width = "0%";
    workshopProgressFill.style.transform = "";
    workshopProgressFill.classList.remove("indeterminate");
    window._wsIndeterminate = false;
    hideProgress();
    setTimeout(refreshModsGrid, 300);
  }

  function findLibraryItem(id) {
    var items = modsItemsCache || [];
    for (var i = 0; i < items.length; i++) {
      if (items[i] && String(items[i].id) === String(id)) return items[i];
    }
    return null;
  }

  // Once the library knows the new item, so a map can be started right away.
  var downloadId = "";
  function announceDownload(details) {
    var id = downloadId;
    var told = false;
    function tell() {
      if (told) return;
      told = true;
      document.removeEventListener("t7-library", tell);
      var item = id && findLibraryItem(id);
      window.T7.toast(
        "Download complete",
        (item && item.name) || details || "It is ready in your library.",
        canPlay(item)
          ? {
              label: "Play",
              run: function () {
                playItem(item);
              },
            }
          : undefined
      );
    }
    document.addEventListener("t7-library", tell);
    setTimeout(tell, 8000);
  }

  function doStartWorkshopDownload(id, displayName, update) {
    try {
      var ex = getExternal();
      if (!ex || !ex.workshopDownload) return;
      var libraryItem = findLibraryItem(id);
      var name = escapeHtml(
        (libraryItem && (libraryItem.name || libraryItem.folder)) ||
          displayName ||
          id
      );
      if (!update && ex.workshopCheckInstalled) {
        var inst = ex.workshopCheckInstalled(String(id));
        if (inst && inst.length > 0) {
          if (libraryItem && libraryItem.needsUpdate) {
            showConfirm(
              "Update available",
              "<strong>" +
                name +
                "</strong> is installed and a newer version is on the Workshop. Update it now?",
              function () {
                doStartWorkshopDownload(id, displayName, true);
              },
              "Update"
            );
          } else {
            showConfirm(
              "Already installed",
              "<strong>" +
                name +
                "</strong> is already installed. Download it again to get the latest version or repair missing files?",
              function () {
                doStartWorkshopDownload(id, displayName, true);
              },
              "Reinstall"
            );
          }
          return;
        }
      }
      var result =
        update && ex.workshopUpdate
          ? ex.workshopUpdate(String(id))
          : ex.workshopDownload(String(id));
      if (result && String(result).indexOf("Error:") === 0) {
        showMessage("Workshop", String(result).replace(/^Error:\s*/, ""));
        return;
      }
      downloadId = String(id);
      var msgEl = document.getElementById("workshopStatusMessage");
      var detEl = document.getElementById("workshopStatusDetails");
      var pctEl = document.getElementById("workshopProgressPercent");
      if (msgEl) {
        msgEl.textContent = "Initializing...";
        msgEl.style.color = "";
      }
      if (detEl) detEl.textContent = "Workshop ID: " + id;
      if (pctEl) pctEl.textContent = "";
      window._lastWorkshopTerminalState = "";
      window._wsMaxProgress = 0;
      window._wsIndeterminate = true;
      workshopProgress.style.display = "block";
      workshopProgressFill.style.width = "0%";
      workshopProgressFill.classList.add("indeterminate");
      workshopDownloadBtn.disabled = true;
      showProgress(
        (update ? "Starting update for " : "Starting download for ") +
          (displayName || id) +
          "...",
        -1
      );
      if (window._workshopPollInterval) {
        clearInterval(window._workshopPollInterval);
      }
      window._workshopPollInterval = setInterval(pollWorkshopStatus, 500);
    } catch (e) {}
  }

  function startWorkshopDownload(id, displayName, update) {
    if (window._workshopPollInterval || workshopQueue) {
      showConfirm(
        "Download in progress",
        'A download is already in progress. Stop it and download "' +
          escapeHtml(displayName || id) +
          '" instead?',
        function () {
          stopWorkshopDownloadCompletely();
          setTimeout(function () {
            doStartWorkshopDownload(id, displayName, update);
          }, 300);
        },
        "Switch"
      );
      return;
    }
    doStartWorkshopDownload(id, displayName, update);
  }

  function pollWorkshopStatus() {
    try {
      var ex = getExternal();
      if (!ex || !ex.workshopGetStatus) return;
      var statusJson = ex.workshopGetStatus();
      if (!statusJson || statusJson.length === 0) return;
      var status =
        typeof statusJson === "string" ? JSON.parse(statusJson) : statusJson;
      if (status.downloadFolder)
        _workshopDownloadFolder = status.downloadFolder;
      if (!window._lastWorkshopTerminalState)
        window._lastWorkshopTerminalState = "";

      if (status.paused !== undefined) {
        var pauseBtn = document.getElementById("workshopProgressPause");
        var pauseFooter = document.getElementById("progressPause");
        if (status.paused && !window._workshopIsPaused) {
          window._workshopIsPaused = true;
          if (pauseBtn) {
            pauseBtn.innerHTML = icon("play");
            pauseBtn.title = "Resume";
          }
          if (pauseFooter) {
            pauseFooter.innerHTML = icon("play");
            pauseFooter.title = "Resume";
          }
        } else if (!status.paused && window._workshopIsPaused) {
          window._workshopIsPaused = false;
          if (pauseBtn) {
            pauseBtn.innerHTML = icon("pause");
            pauseBtn.title = "Pause";
          }
          if (pauseFooter) {
            pauseFooter.innerHTML = icon("pause");
            pauseFooter.title = "Pause";
          }
        }
      }

      var msgEl = document.getElementById("workshopStatusMessage");
      var detEl = document.getElementById("workshopStatusDetails");
      var pctEl = document.getElementById("workshopProgressPercent");

      if (status.message && status.message.length > 0) {
        workshopProgress.style.display = "block";
        if (msgEl) msgEl.textContent = status.message;
        if (detEl) detEl.textContent = status.details || "";

        if (status.progress !== undefined && status.progress > 0) {
          if (window._wsIndeterminate) {
            window._wsIndeterminate = false;
            workshopProgressFill.classList.remove("indeterminate");
            workshopProgressFill.style.transform = "";
            var pf2 = document.getElementById("progressFill");
            if (pf2) {
              pf2.classList.remove("indeterminate");
              pf2.style.transform = "";
            }
          }
          var p = Math.min(status.progress, 99);
          workshopProgressFill.style.width = p + "%";
          if (pctEl) pctEl.textContent = p.toFixed(1) + "%";
          showProgress(status.message, p, status.details);
        } else {
          if (!window._wsIndeterminate) {
            window._wsIndeterminate = true;
            workshopProgressFill.classList.add("indeterminate");
            var pf3 = document.getElementById("progressFill");
            if (pf3) pf3.classList.add("indeterminate");
          }
          if (pctEl) pctEl.textContent = "";
          showProgress(status.message, -1, status.details);
        }

        var isDone = status.message.indexOf("Done") !== -1;
        var isError = status.message.indexOf("Error") !== -1;
        var isCanceled = status.message.indexOf("Canceled") !== -1;
        var isAlready = status.message.indexOf("Already installed") !== -1;

        if (isDone || isError || isCanceled || isAlready) {
          if (window._workshopPollInterval) {
            clearInterval(window._workshopPollInterval);
            window._workshopPollInterval = null;
          }
          workshopDownloadBtn.disabled = false;
          setTimeout(refreshModsGrid, 500);
          if (window._lastWorkshopTerminalState !== status.message) {
            window._lastWorkshopTerminalState = status.message;
            if (isDone) {
              if (msgEl) msgEl.style.color = "#3fe86a";
              announceDownload(status.details);
            } else if (isCanceled) {
              if (msgEl) msgEl.style.color = "#ffb52e";
            } else if (isAlready) {
          if (msgEl) msgEl.style.color = "";
              showMessage(
                "Already installed",
                status.details ||
                  "This item is already installed. Remove it first to reinstall."
              );
            } else {
              if (msgEl) msgEl.style.color = "#ff6a71";
              showMessage(
                "Workshop error",
                status.message + (status.details ? "\n" + status.details : "")
              );
            }
          }
          if (isCanceled) {
            workshopProgress.style.display = "none";
          if (msgEl) msgEl.style.color = "";
            hideProgress();
          } else if (isAlready) {
            workshopProgress.style.display = "none";
          if (msgEl) msgEl.style.color = "";
            hideProgress();
          } else if (isDone) {
            if (workshopId) workshopId.value = "";
            setTimeout(function () {
              workshopProgress.style.display = "none";
          if (msgEl) msgEl.style.color = "";
            }, 4000);
            setTimeout(hideProgress, 4000);
          } else if (isError) {
            setTimeout(function () {
              workshopProgress.style.display = "none";
          if (msgEl) msgEl.style.color = "";
            }, 5000);
            setTimeout(hideProgress, 5000);
          }
        }
      }
    } catch (e) {}
  }

  workshopDownloadBtn.onclick = function () {
    var id = ((workshopId && workshopId.value) || "").replace(/^\s+|\s+$/g, "");
    if (!id) {
      workshopId.focus();
      window.T7.toast("Nothing to download", "Paste a Steam Workshop link or ID first.");
      return;
    }
    startWorkshopDownload(id, id);
  };

  var workshopProgressCancel = document.getElementById(
    "workshopProgressCancel"
  );
  if (workshopProgressCancel)
    workshopProgressCancel.onclick = function () {
      stopWorkshopDownloadCompletely();
    };

  var workshopProgressPause = document.getElementById("workshopProgressPause");
  window._workshopIsPaused = false;
  if (workshopProgressPause) {
    workshopProgressPause.onclick = function () {
      try {
        var ex = getExternal();
        if (!ex) return;
        if (window._workshopIsPaused) {
          if (ex.workshopResumeDownload) ex.workshopResumeDownload();
          window._workshopIsPaused = false;
          workshopProgressPause.innerHTML = icon("pause");
          workshopProgressPause.title = "Pause";
          var pf = document.getElementById("progressPause");
          if (pf) {
            pf.innerHTML = icon("pause");
            pf.title = "Pause";
          }
        } else {
          if (ex.workshopPauseDownload) ex.workshopPauseDownload();
          window._workshopIsPaused = true;
          workshopProgressPause.innerHTML = icon("play");
          workshopProgressPause.title = "Resume";
          var pf2 = document.getElementById("progressPause");
          if (pf2) {
            pf2.innerHTML = icon("play");
            pf2.title = "Resume";
          }
        }
      } catch (e) {}
    };
  }

  var progressPauseBtn = document.getElementById("progressPause");
  if (progressPauseBtn) {
    progressPauseBtn.onclick = function () {
      if (workshopProgressPause) workshopProgressPause.click();
    };
  }

  document.getElementById("progressCancel").onclick = function () {
    stopWorkshopDownloadCompletely();
  };

  progressOpenFolder.onclick = function () {
    if (_workshopDownloadFolder && _workshopDownloadFolder.length > 0) {
      try {
        getExternal().openFolder(_workshopDownloadFolder);
      } catch (e) {}
    }
  };

  var _modsListPollInterval = null;
  var _removeProgressPollInterval = null;

  var libraryType = document.getElementById("libraryTypeSelect");
  function itemType(item) {
    return String(item.type || "mod").toLowerCase() === "map" ? "map" : "mod";
  }
  function itemSize(item) {
    return (
      parseInt(item.localSize, 10) || parseInt(item.file_size, 10) || 0
    );
  }
  function typeLabel(item) {
    if (itemType(item) === "mod") return "Mod";
    var mode = /^(zm|mp|cp)_/i.exec(item.internalName || item.folder || "");
    var names = { zm: "Zombies Map", mp: "Multiplayer Map", cp: "Campaign Map" };
    return mode ? names[mode[1].toLowerCase()] : "Custom Map";
  }
  function filterLibrary(type) {
    libraryType.value = type;
    librarySearchInput.value = "";
    modsPage = 1;
    if (modsInitialized) renderModsPage();
  }
  libraryType.onchange = function () {
    modsPage = 1;
    renderModsPage();
  };

  function getFilteredModsItems() {
    var query = librarySearchInput.value.trim().toLowerCase();
    var type = libraryType.value;
    librarySearchClearBtn.hidden = !query;
    return (modsItemsCache || []).filter(function (item) {
      if (type === "update" ? !item.needsUpdate : type && itemType(item) !== type)
        return false;
      return (
        [item.name, item.folder, item.type, item.description, item.id, item.source]
          .join(" ")
          .toLowerCase()
          .indexOf(query) !== -1
      );
    });
  }

  function showLibraryNumbers() {
    var items = modsItemsCache || [];
    var maps = items.filter(function (item) {
      return itemType(item) === "map";
    }).length;
    var bytes = items.reduce(function (sum, item) {
      return sum + itemSize(item);
    }, 0);
    var updates = items.filter(function (item) {
      return item.needsUpdate && item.id;
    }).length;
    document.getElementById("checkUpdatesBtn").lastElementChild.textContent =
      updates ? "Update All (" + updates + ")" : "Check Updates";
    document.getElementById("statMaps").textContent = maps;
    document.getElementById("statMods").textContent = items.length - maps;
    libraryItemCount.textContent = items.length;
    document.getElementById("statSpace").textContent =
      bytes > 1073741824 ? (bytes / 1073741824).toFixed(1) + " GB" : formatSize(bytes);
  }

  function setLibraryRefreshing(refreshing) {
    modsRefreshInFlight = refreshing;
    if (!workshopRefreshBtn) return;
    workshopRefreshBtn.disabled = refreshing;
    workshopRefreshBtn.lastElementChild.textContent = refreshing
      ? "Refreshing..."
      : "Refresh";
  }

  var libraryGridBtn = document.getElementById("libraryGridBtn");
  var libraryListBtn = document.getElementById("libraryListBtn");
  function applyLibraryViewMode() {
    var listMode = libraryViewMode === "list";
    modsPageSize = listMode ? 40 : 24;
    modsGrid.classList.toggle("list-view", listMode);
    libraryListBtn.classList.toggle("active", listMode);
    libraryGridBtn.classList.toggle("active", !listMode);
    libraryListBtn.setAttribute("aria-pressed", String(listMode));
    libraryGridBtn.setAttribute("aria-pressed", String(!listMode));
  }

  function removeLibraryItemFromCache(folderName, itemPath) {
    var folder = String(folderName || "").toLowerCase();
    var path = String(itemPath || "").toLowerCase();
    var remaining = [];
    for (var i = 0; i < modsItemsCache.length; i++) {
      var item = modsItemsCache[i] || {};
      var samePath = path && String(item.path || "").toLowerCase() === path;
      var sameFolder =
        folder && String(item.folder || "").toLowerCase() === folder;
      if (!samePath && !sameFolder) remaining.push(item);
    }
    modsItemsCache = remaining;
    document.dispatchEvent(new CustomEvent("t7-library"));
    renderModsPage();
  }

  if (librarySearchInput) {
    librarySearchInput.oninput = function () {
      modsPage = 1;
      renderModsPage();
    };
  }

  if (librarySearchClearBtn) {
    librarySearchClearBtn.onclick = function () {
      if (librarySearchInput) {
        librarySearchInput.value = "";
        librarySearchInput.focus();
      }
      modsPage = 1;
      renderModsPage();
    };
  }

  function setLibraryView(mode) {
    libraryViewMode = mode;
    try {
      localStorage.setItem("libraryViewMode", mode);
    } catch (e) {}
    modsPage = 1;
    applyLibraryViewMode();
    renderModsPage();
  }
  libraryGridBtn.onclick = function () {
    setLibraryView("grid");
  };
  libraryListBtn.onclick = function () {
    setLibraryView("list");
  };

  applyLibraryViewMode();

  function startRemoveProgressPoll() {
    var bar = document.getElementById("removeProgressBar");
    var msg = document.getElementById("removeMsg");
    var det = document.getElementById("removeDetails");
    var fill = document.getElementById("removeFill");
    if (!bar) return;
    bar.style.display = "block";
    if (msg) msg.textContent = "Removing...";
    if (det) det.textContent = "";
    if (fill) {
      fill.style.width = "0%";
      fill.classList.add("indeterminate");
    }
    if (_removeProgressPollInterval) clearInterval(_removeProgressPollInterval);
    var pollCount = 0;
    var removalFailure = "";
    _removeProgressPollInterval = setInterval(function () {
      pollCount++;
      if (pollCount > 600) {
        clearInterval(_removeProgressPollInterval);
        _removeProgressPollInterval = null;
        bar.style.display = "none";
        refreshModsGrid();
        return;
      }
      try {
        var ex = getExternal();
        if (!ex || !ex.getRemoveStatus) return;
        var sj = ex.getRemoveStatus();
        if (!sj) return;
        var st = typeof sj === "string" ? JSON.parse(sj) : sj;
        if (
          st.message &&
          (st.message.toLowerCase().indexOf("failed") !== -1 ||
            st.message.toLowerCase().indexOf("error") !== -1)
        )
          removalFailure = st.details || st.message;
        if (msg) msg.textContent = st.message || "Removing...";
        if (det) det.textContent = st.details || "";
        if (fill) {
          if (st.progress >= 0 && st.progress <= 100) {
            fill.classList.remove("indeterminate");
            fill.style.transform = "";
            fill.style.width = Math.min(st.progress, 100) + "%";
          } else {
            fill.classList.add("indeterminate");
            fill.style.width = "";
          }
        }
        if (!st.running) {
          clearInterval(_removeProgressPollInterval);
          _removeProgressPollInterval = null;
          setTimeout(function () {
            bar.style.display = "none";
            if (fill) {
              fill.classList.remove("indeterminate");
              fill.style.width = "0%";
              fill.style.transform = "";
            }
            refreshModsGrid();
            if (removalFailure) showMessage("Removal failed", removalFailure);
          }, 150);
        }
      } catch (e) {}
    }, 200);
  }

  function readLibraryList(ex) {
    var list = ex.workshopList();
    return list ? (typeof list === "string" ? JSON.parse(list) : list) : [];
  }

  function showLibraryState(html) {
    modsGrid.innerHTML = html;
    modsPagination.style.display = "none";
  }

  function finishModsRefresh(items) {
    modsItemsCache = items;
    document.dispatchEvent(new CustomEvent("t7-library"));
    modsInitialized = true;
    renderModsPage();
    setLibraryRefreshing(false);
    if (modsRefreshQueued) {
      modsRefreshQueued = false;
      refreshModsGrid();
    }
  }

  function refreshModsGrid() {
    if (modsRefreshInFlight) {
      modsRefreshQueued = true;
      return;
    }
    var ex = getExternal();
    if (!ex || !ex.workshopListAsync) {
      modsInitialized = true;
      renderModsPage();
      return;
    }
    try {
      if (!modsInitialized) {
        var cached = readLibraryList(ex);
        if (cached.length) {
          finishModsRefresh(cached);
        } else {
          showLibraryState(
            new Array(9).join('<div class="card lib-card is-loading"></div>')
          );
        }
      }
      setLibraryRefreshing(true);
      ex.workshopListAsync();
      if (_modsListPollInterval) clearInterval(_modsListPollInterval);
      var polls = 0;
      _modsListPollInterval = setInterval(function () {
        try {
          if (ex.workshopListIsLoading() === "true" && ++polls < 300) return;
          clearInterval(_modsListPollInterval);
          _modsListPollInterval = null;
          finishModsRefresh(readLibraryList(ex));
        } catch (e) {
          clearInterval(_modsListPollInterval);
          _modsListPollInterval = null;
          setLibraryRefreshing(false);
          if (!modsItemsCache.length)
            showLibraryState(emptyState("warn", "The library could not be read.", "Try Again"));
        }
      }, 100);
    } catch (e) {
      setLibraryRefreshing(false);
      if (!modsItemsCache.length)
        showLibraryState(emptyState("warn", "The library could not be read.", "Try Again"));
    }
  }

  function removeItem(item) {
    var folderName = item.folder || "";
    var itemName = item.name || item.folder;
    var itemPath = item.path || "";
    if (!itemPath) {
      showMessage("Remove", "Its folder is already gone. Press Refresh to update the list.");
      return;
    }
    var rb =
      "Remove <strong>" +
      escapeHtml(itemName || folderName) +
      "</strong> from your game folder?";
    showConfirm("Remove workshop item", rb, function () {
      var ex = getExternal();
      if (!ex) {
        showMessage("Remove", "It could not be removed. Close TrapShack, open it again and try once more.");
        return;
      }
      var done = false;
      var removeResult = "";
      try {
        removeResult = ex.workshopRemoveByPath(itemPath);
        done = removeResult === "started";
      } catch (e) {}
      if (done) {
        removeLibraryItemFromCache(folderName, itemPath);
        startRemoveProgressPoll();
      } else if (removeResult === "already_running") {
        showMessage("Remove", "Something else is being removed right now. Try again in a moment.");
      } else {
        showMessage("Remove", "It could not be removed. Close TrapShack, open it again and try once more.");
      }
    });
  }

  function viewOnSteam(item) {
    try {
      getExternal().openUrl(
        "https://steamcommunity.com/sharedfiles/filedetails/?id=" + item.id
      );
    } catch (e) {}
  }
  function openItemFolder(item) {
    try {
      getExternal().openFolder(item.path);
    } catch (e) {}
  }
  function updateItem(item) {
    startWorkshopDownload(item.id, item.name || item.folder, true);
  }

  function libraryCard(item) {
    var name = item.name || item.folder || "Untitled";
    var size = itemSize(item);
    var card = document.createElement("div");
    card.className = "card lib-card";
    card.tabIndex = 0;
    card.innerHTML =
      '<div class="card-image">' +
      (item.image
        ? '<img src="' + escapeHtml(item.image) +
          '" alt="" loading="lazy" decoding="async">'
        : '<div class="no-image">' +
          icon(itemType(item) === "map" ? "map" : "puzzle") + "</div>") +
      '<span class="card-badge"><svg class="i bo3" aria-hidden="true"><use href="#i-bo3"></use></svg></span>' +
      '</div><div class="card-body"><h3>' + escapeHtml(name) + "</h3>" +
      '<div class="card-meta">' +
      icon(itemType(item) === "map" ? "map" : "puzzle") + "<span>" +
      typeLabel(item) + '</span></div><div class="card-meta">' +
      icon("layers") + "<span>" + (size ? formatSize(size) : "Unknown size") +
      '</span></div><div class="card-foot"><span class="pill' +
      (item.needsUpdate ? " is-update" : "") + '">' +
      icon(item.needsUpdate ? "sync" : "okring") +
      (item.needsUpdate ? "Update" : "Installed") +
      "</span>" +
      (canPlay(item)
        ? '<button type="button" class="btn btn-primary" data-do="play">' +
          icon("play") + "</button>"
        : "") +
      (item.needsUpdate || !canPlay(item)
        ? '<button type="button" class="btn" data-do="main"></button>'
        : "") +
      '<button type="button" class="btn" data-do="more" aria-label="More actions">' +
      icon("dots") + "</button></div></div>";
    var image = card.querySelector("img");
    if (image)
      image.onerror = function () {
        image.outerHTML = '<div class="no-image">' + icon("map") + "</div>";
      };
    var main = card.querySelector('[data-do="main"]');
    if (main) {
      main.innerHTML = icon(item.needsUpdate ? "download" : "folder");
      main.title = item.needsUpdate ? "Update now" : "Open folder";
      main.setAttribute("aria-label", main.title + ": " + name);
      main.disabled = !item.needsUpdate && !item.path;
      main.onclick = function (e) {
        e.stopPropagation();
        if (item.needsUpdate) updateItem(item);
        else openItemFolder(item);
      };
    }
    var playBtn = card.querySelector('[data-do="play"]');
    if (playBtn) {
      playBtn.title = "Play";
      playBtn.setAttribute("aria-label", "Play " + name);
      playBtn.onclick = function (e) {
        e.stopPropagation();
        playItem(item);
      };
    }
    var more = card.querySelector('[data-do="more"]');
    more.onclick = function (e) {
      e.stopPropagation();
      window.T7.menu(more, [
        canPlay(item)
          ? { icon: "play", label: "Play", run: function () { playItem(item); } }
          : undefined,
        { icon: "info", label: "Details", run: function () { showLibraryModModal(item); } },
        item.path
          ? { icon: "folder", label: "Open folder", run: function () { openItemFolder(item); } }
          : undefined,
        item.id
          ? { icon: "steam", label: "View on Steam", run: function () { viewOnSteam(item); } }
          : undefined,
        item.id
          ? { icon: "sync", label: item.needsUpdate ? "Update now" : "Download again", run: function () { updateItem(item); } }
          : undefined,
        null,
        { icon: "trash", label: "Remove", danger: true, run: function () { removeItem(item); } },
      ]);
    };
    card.onclick = function () {
      showLibraryModModal(item);
    };
    card.onkeydown = function (e) {
      if (e.key === "Enter" && e.target === card) showLibraryModModal(item);
    };
    return card;
  }

  function renderModsPage() {
    var visibleItems = getFilteredModsItems();
    showLibraryNumbers();
    if (!visibleItems.length) {
      showLibraryState(
        modsItemsCache.length
          ? emptyState("search", "Nothing in your library matches.", "Show Everything")
          : emptyState("box", "No custom maps or mods yet.", "Browse Workshop")
      );
      return;
    }
    var totalPages = Math.ceil(visibleItems.length / modsPageSize);
    modsPage = Math.max(1, Math.min(modsPage, totalPages));
    var fragment = document.createDocumentFragment();
    visibleItems
      .slice((modsPage - 1) * modsPageSize, modsPage * modsPageSize)
      .forEach(function (item) {
        fragment.appendChild(libraryCard(item));
      });
    modsGrid.replaceChildren(fragment);
    if (totalPages < 2) {
      modsPagination.style.display = "none";
      return;
    }
    showPager(modsPagination, modsPage, modsPageSize, visibleItems.length, function (target) {
      modsPage = target;
      renderModsPage();
      modsGrid.parentNode.scrollTop = 0;
    });
  }

  if (workshopRefreshBtn)
    workshopRefreshBtn.onclick = function () {
      refreshModsGrid();
    };

  document.getElementById("deleteAllModsBtn").onclick = function () {
    var items = modsItemsCache || [];
    if (!items.length) {
      window.T7.toast("Library", "There is nothing to delete.");
      return;
    }
    var lh =
      '<p style="margin:0 0 8px 0;">Remove <strong>' +
      items.length +
      "</strong> workshop item" +
      (items.length !== 1 ? "s" : "") +
      " from your game folder? This cannot be undone.</p>";
    if (items.length > 0) {
      lh += '<ul class="confirm-item-list">';
      for (var ci = 0; ci < items.length; ci++) {
        var cItem = items[ci];
        var cName = escapeHtml(cItem.name || cItem.folder || "Unknown");
        var cSz2 =
          parseInt(cItem.localSize, 10) || parseInt(cItem.file_size, 10) || 0;
        var cSzStr = cSz2 > 0 ? formatSize(cSz2) : "";
        lh +=
          '<li><span class="item-name">' +
          cName +
          "</span>" +
          (cSzStr ? '<span class="item-size">' + cSzStr + "</span>" : "") +
          "</li>";
      }
      lh += "</ul>";
    }
    showConfirm("Delete all mods", lh, function () {
      var ex = getExternal();
      if (!ex) return;
      var done = false;
      var removeResult = "";
      try {
        removeResult = ex.workshopRemoveAll();
        done = removeResult === "started";
      } catch (e1) {}
      if (done) {
        modsItemsCache = [];
        modsPage = 1;
        renderModsPage();
        startRemoveProgressPoll();
      } else if (removeResult === "already_running") {
        showMessage("Delete all mods", "Something else is being removed right now. Try again in a moment.");
      }
    });
  };

  document.getElementById("checkUpdatesBtn").onclick = function () {
    var wsStatus = document.getElementById("workshopStatus");
    if (window._workshopPollInterval || workshopQueue) {
      showMessage("Library", "Wait for the running download or stop it first.");
      return;
    }
    try {
      var ex = getExternal();
      if (!ex || !ex.workshopList) {
        if (wsStatus) wsStatus.textContent = "Cannot check updates.";
        return;
      }
      document.getElementById("checkUpdatesBtn").disabled = true;
      if (ex.workshopListAsync) ex.workshopListAsync();
      var cpCount = 0;
      var checkPoll = setInterval(function () {
        cpCount++;
        if (cpCount > 300) {
          clearInterval(checkPoll);
          document.getElementById("checkUpdatesBtn").disabled = false;
          return;
        }
        try {
          var ex2 = getExternal();
          if (!ex2) return;
          var isLoading =
            ex2.workshopListIsLoading && ex2.workshopListIsLoading() === "true";
          if (!isLoading) {
            clearInterval(checkPoll);
            var list = ex2.workshopList();
            if (!list || list.length === 0) {
              document.getElementById("checkUpdatesBtn").disabled = false;
              return;
            }
            var items2 = typeof list === "string" ? JSON.parse(list) : list;
            modsItemsCache = items2;
            modsPage = 1;
            renderModsPage();
            var toUpdate = [];
            for (var ui = 0; ui < items2.length; ui++) {
              if (
                items2[ui].needsUpdate &&
                items2[ui].id &&
                String(items2[ui].id).length > 0
              )
                toUpdate.push(items2[ui]);
            }
            if (toUpdate.length === 0) {
              document.getElementById("checkUpdatesBtn").disabled = false;
              window.T7.toast("Library", "Everything is up to date.");
              return;
            }
            runWorkshopQueue(
              toUpdate.map(function (item) {
                return item.id;
              }),
              true,
              function () {
                document.getElementById("checkUpdatesBtn").disabled = false;
              }
            );
          }
        } catch (e) {
          document.getElementById("checkUpdatesBtn").disabled = false;
        }
      }, 100);
    } catch (e) {
      document.getElementById("checkUpdatesBtn").disabled = false;
    }
  };

  document.getElementById("manageInstallBtn").onclick = function () {
    if (manageInstallPopup) manageInstallPopup.classList.add("active");
    loadComponents();
  };

  function hideManagePopup() {
    if (manageInstallPopup) manageInstallPopup.classList.remove("active");
  }
  manageInstallPopup.querySelector(".popup-close").onclick = hideManagePopup;
  document.getElementById("popupCancel").onclick = hideManagePopup;
  manageInstallPopup.onclick = function (e) {
    if (e.target === manageInstallPopup) hideManagePopup();
  };

  var componentSelection = {
    campaign: false,
    multiplayer: false,
    zombies: false,
  };
  var modeFilesInfo = {};

  function loadComponents() {
    var list = document.getElementById("componentsList");
    list.innerHTML =
      '<div class="diagnostics-empty">Scanning files...</div>';
    componentSelection = {
      campaign: false,
      multiplayer: false,
      zombies: false,
    };
    try {
      var ex = getExternal();
      if (ex && ex.getModeFilesInfo) {
        var raw = ex.getModeFilesInfo();
        modeFilesInfo = typeof raw === "string" ? JSON.parse(raw) : raw;
      } else {
        modeFilesInfo = {};
      }
    } catch (e) {
      modeFilesInfo = {};
    }
    var items = [
      { id: "campaign", name: "Campaign", prefix: "cp_" },
      { id: "multiplayer", name: "Multiplayer", prefix: "mp_" },
      { id: "zombies", name: "Zombies", prefix: "zm_" },
    ];
    list.innerHTML = "";
    for (var i = 0; i < items.length; i++) {
      var it = items[i];
      var info = modeFilesInfo[it.id] || {
        count: 0,
        size: 0,
        sizeHuman: "0 B",
      };
      var installed = info.count > 0;
      var sizeText = installed
        ? info.sizeHuman + " (" + info.count + " files)"
        : "Not installed";
      var div = document.createElement("div");
      div.className = "component-item";
      if (!installed) div.style.opacity = "0.5";
      div.innerHTML =
        '<div class="component-checkbox">' +
        '<input type="checkbox" id="comp-' +
        it.id +
        '" data-comp="' +
        it.id +
        '"' +
        (installed ? "" : " disabled") +
        ">" +
        '<span class="checkbox-visual"></span></div>' +
        '<div class="component-info"><div class="component-name">' +
        it.name +
        "</div>" +
        '<span class="component-size">' +
        sizeText +
        "</span></div>";
      list.appendChild(div);
      if (installed) {
        var cb = div.querySelector('input[type="checkbox"]');
        cb.onchange = function () {
          componentSelection[this.getAttribute("data-comp")] = this.checked;
        };
        div.onclick = function (e) {
          if (e.target.type !== "checkbox") {
            var inp = this.querySelector('input[type="checkbox"]');
            if (inp && !inp.disabled) {
              inp.checked = !inp.checked;
              componentSelection[inp.getAttribute("data-comp")] = inp.checked;
            }
          }
        };
      }
    }
  }

  document.getElementById("popupApply").onclick = function () {
    var selected = [];
    var names = [];
    var prefixMap = { campaign: "cp_", multiplayer: "mp_", zombies: "zm_" };
    var nameMap = {
      campaign: "Campaign",
      multiplayer: "Multiplayer",
      zombies: "Zombies",
    };
    for (var key in componentSelection) {
      if (
        componentSelection[key] &&
        modeFilesInfo[key] &&
        modeFilesInfo[key].count > 0
      ) {
        selected.push(prefixMap[key]);
        names.push(nameMap[key] + " (" + modeFilesInfo[key].sizeHuman + ")");
      }
    }
    if (selected.length === 0) {
      showMessage(
        "Remove game modes",
        "Pick at least one mode that is installed."
      );
      return;
    }
    hideManagePopup();
    showConfirm(
      "Delete Game Modes",
      "Are you sure you want to remove " +
        names.join(", ") +
        "? This cannot be undone.",
      function () {
        try {
          var ex = getExternal();
          if (ex && ex.removeModeFiles) {
            var result = ex.removeModeFiles(selected.join(","));
            var r = typeof result === "string" ? JSON.parse(result) : result;
            var msg =
              "Removed " + r.removedCount + " files (" + r.removedSize + ")";
            if (r.failedCount > 0)
              msg +=
                "\n" +
                r.failedCount +
                " files are in use. Close the game and try again.";
            if (r.failedCount > 0) showMessage("Files removed", msg);
            else window.T7.toast("Files removed", msg);
            loadComponents();
            window.T7.checkInstall();
          }
        } catch (e) {
          showMessage("Remove game modes", "The files could not be removed. Close the game and try again.");
        }
      }
    );
  };

  (function () {
    var verifyPopup = document.getElementById("verifyPopup");
    var verifyStartBtn = document.getElementById("verifyStartBtn");
    var verifyCancelBtn = document.getElementById("verifyCancelBtn");
    var verifyProgressSection = document.getElementById(
      "verifyProgressSection"
    );
    var verifyStatusMsg = document.getElementById("verifyStatusMsg");
    var verifyProgressFill2 = document.getElementById("verifyProgressFill");
    var verifyProgressPct = document.getElementById("verifyProgressPct");
    var verifyStatusDetails = document.getElementById("verifyStatusDetails");
    var verifyResults = document.getElementById("verifyResults");
    var verifyCloseBtn = document.getElementById("verifyPopupClose");
    var verifyModeBtns = document.querySelectorAll(".verify-mode-btn");
    var selectedVerifyMode = "all";
    var verifyPollInterval = null;
    var verifyMaxPct = 0;

    function resetVerifyUI() {
      verifyProgressSection.classList.remove("active");
      verifyResults.classList.remove("active");
      verifyResults.innerHTML = "";
      verifyStartBtn.style.display = "";
      verifyStartBtn.textContent = "Start check";
      verifyCancelBtn.style.display = "none";
      verifyProgressFill2.style.width = "0%";
      verifyProgressPct.textContent = "0%";
      verifyStatusMsg.textContent = "";
      verifyStatusMsg.style.color = "";
      verifyStatusDetails.textContent = "";
      verifyMaxPct = 0;
      for (var i = 0; i < verifyModeBtns.length; i++)
        verifyModeBtns[i].disabled = false;
    }

    function showVerifyPopup() {
      resetVerifyUI();
      verifyPopup.classList.add("active");
    }
    function hideVerifyPopup() {
      try {
        getExternal().cancelVerify();
      } catch (e) {}
      if (verifyPollInterval) {
        clearInterval(verifyPollInterval);
        verifyPollInterval = null;
      }
      verifyPopup.classList.remove("active");
      resetVerifyUI();
    }

    function showVerifyResults(changedFiles) {
      verifyResults.innerHTML = "";
      verifyResults.classList.add("active");
      if (!changedFiles.length) {
        verifyResults.innerHTML =
          '<div class="verify-results-ok">Everything is fine. No file has changed.</div>';
      } else {
        var html =
          '<div style="color:#ff6a71;font-weight:600;margin-bottom:0.6rem;">' +
          changedFiles.length +
          " file" +
          (changedFiles.length > 1 ? "s" : "") +
          " with issues:</div>";
        html += '<div class="verify-results-bad">';
        for (var i = 0; i < changedFiles.length; i++) {
          var raw = changedFiles[i];
          var isWarning = raw.indexOf("[warning]") === 0;
          var display = raw.replace(/^\[(warning|error)\]\s*/, "");
          var color = isWarning
            ? "color:rgba(234, 179, 8,0.88)"
            : "color:rgba(255, 31, 42,0.88)";
          html +=
            '<div class="verify-file-item" style="' +
            color +
            '">' +
            escapeHtml(display) +
            "</div>";
        }
        html += "</div>";
        verifyResults.innerHTML = html;
      }
    }

    document.getElementById("verifyBtn").onclick = function () {
      showVerifyPopup();
    };

    verifyCloseBtn.onclick = hideVerifyPopup;
    verifyPopup.onclick = function (e) {
      if (e.target === verifyPopup) hideVerifyPopup();
    };

    for (var vi = 0; vi < verifyModeBtns.length; vi++) {
      (function (btn) {
        btn.onclick = function () {
          for (var j = 0; j < verifyModeBtns.length; j++)
            verifyModeBtns[j].classList.remove("selected");
          btn.classList.add("selected");
          selectedVerifyMode = btn.getAttribute("data-mode");
        };
      })(verifyModeBtns[vi]);
    }

    verifyCancelBtn.onclick = function () {
      try {
        var ex = getExternal();
        if (ex && ex.cancelVerify) ex.cancelVerify();
      } catch (e) {}
      verifyCancelBtn.disabled = true;
    };

    function startVerify() {
      try {
        var ex = getExternal();
        if (!ex) {
          showMessage("Verify game files", "The check could not start. Close TrapShack, open it again and try once more.");
          return;
        }
        var result = ex.verifyGameFiles(selectedVerifyMode);
        if (result === "already_running") {
          showMessage("Verify game files", "The files are being checked already.");
          return;
        }
        verifyMaxPct = 0;
        verifyResults.classList.remove("active");
        verifyResults.innerHTML = "";
        verifyStartBtn.style.display = "none";
        verifyCancelBtn.style.display = "";
        verifyCancelBtn.disabled = false;
        verifyProgressSection.classList.add("active");
        for (var k = 0; k < verifyModeBtns.length; k++)
          verifyModeBtns[k].disabled = true;

        verifyPollInterval = setInterval(function () {
          try {
            var ex2 = getExternal();
            if (!ex2 || !ex2.getVerifyStatus) return;
            var raw = ex2.getVerifyStatus();
            var st = typeof raw === "string" ? JSON.parse(raw) : raw;
            var rawPct = Math.min(st.progress || 0, 100);
            if (rawPct > verifyMaxPct) verifyMaxPct = rawPct;
            var pct = verifyMaxPct;
            verifyStatusMsg.textContent = st.message || "";
            verifyStatusMsg.style.color = "";
            verifyProgressFill2.style.width = pct.toFixed(1) + "%";
            verifyProgressPct.textContent = pct.toFixed(1) + "%";
            verifyStatusDetails.textContent = st.details || "";
            if (st.running) return;
            clearInterval(verifyPollInterval);
            verifyPollInterval = null;
            verifyCancelBtn.style.display = "none";
            verifyStartBtn.style.display = "";
            verifyStartBtn.textContent = "Check again";
            for (var k = 0; k < verifyModeBtns.length; k++)
              verifyModeBtns[k].disabled = false;
            // Anything that ends early has said why in its message.
            if (st.progress >= 100) showVerifyResults(st.changedFiles || []);
            else if (st.message !== "Cancelled")
              verifyStatusMsg.style.color = "#ff6a71";
          } catch (e) {}
        }, 200);
      } catch (e) {
        showMessage(
          "Verify game files",
          "The check could not start. Close TrapShack, open it again and try once more."
        );
      }
    }

    verifyStartBtn.onclick = startVerify;
  })();

  // Workshop maps do not load while mods are off.
  window.T7.playMap = function (map, fromWorkshop) {
    if (document.getElementById("playBtn").disabled) {
      window.T7.toast("Already running", "Close the game first, then pick a map here.");
      return;
    }
    window.T7.chooseMode(map.slice(0, 2));
    var safe = document.querySelector(
      '.launch-option-card[data-option="safe-mode"]'
    );
    if (fromWorkshop && safe.classList.contains("active")) {
      showConfirm(
        "Turn on mods?",
        "This map comes from the Workshop and needs mods to be on.",
        function () {
          safe.click();
          play(map);
        }
      );
      return;
    }
    play(map);
  };
  document.getElementById("playBtn").onclick = function () {
    play("");
  };
  function play(map) {
    try {
      var opts = window.getSelectedLaunchOption();
      // Joining a friend decides the mode by itself.
      var mode = window.T7.joining ? "" : window.T7.mode;
      var invites = window.T7.joining ? "" : window.T7.takeInvites();

      var launchOptionTokens = opts.toLowerCase().split(/\s+/);
      var hasKeepLauncher =
        launchOptionTokens.indexOf("keep-launcher") !== -1 ||
        launchOptionTokens.indexOf("keeplauncher") !== -1;
      var keepLauncher = hasKeepLauncher || !getSetting("closeLauncher");
      var startGame = function () {
        window.T7.launching();
        var result = getExternal().launchGame(
          window.getPlayerName(),
          opts,
          mode,
          invites,
          map
        );
        if (result === "error") window.T7.launchFailed();
      };
      if ((window._workshopPollInterval || workshopQueue) && !keepLauncher) {
        showConfirm(
          "Download in progress",
          "A workshop download is in progress. Keep the launcher open while you play?",
          function () {
            startGame();
          }
        );
        return;
      }

      if (keepLauncher) {
        startGame();
        return;
      }

      window.T7.launching();
      getExternal().runGame(window.getPlayerName(), opts, mode, invites, map);
    } catch (e) {}
  }

  function setupPathBtn(btnId, pathDisplayIds) {
    var btn = document.getElementById(btnId);
    if (!btn) return;
    btn.onclick = function () {
      try {
        var ex = getExternal();
        if (!ex || !ex.openFolderPicker) return;
        var r = ex.openFolderPicker();
        if (r === "busy") return;
        btn.disabled = true;
        var poll = setInterval(function () {
          try {
            var ex2 = getExternal();
            if (!ex2 || !ex2.getFolderPickerResult) {
              clearInterval(poll);
              btn.disabled = false;
              return;
            }
            var result = ex2.getFolderPickerResult();
            if (result === "pending") return;
            clearInterval(poll);
            btn.disabled = false;
            if (result === "cancelled") return;
            if (result === "invalid") {
              showMessage(
                "Wrong folder",
                "BlackOps3.exe is not in there. Pick the folder called Call of Duty Black Ops III. In Steam, right-click the game, then Manage and Browse local files shows you where it is."
              );
              return;
            }
            for (var di = 0; di < pathDisplayIds.length; di++) {
              var el = document.getElementById(pathDisplayIds[di]);
              if (el) el.textContent = result;
            }
            document.getElementById("restartNotice").hidden = false;
            window.T7.checkInstall();
            window.T7.toast(
              "Game folder changed",
              "Restart TrapShack for the change to take full effect."
            );
          } catch (e) {
            clearInterval(poll);
            btn.disabled = false;
          }
        }, 200);
      } catch (e) {
        btn.disabled = false;
      }
    };
  }

  setupPathBtn("setPathBtn", ["currentPathDisplay", "settingsPathDisplay"]);
  setupPathBtn("settingsChangePathBtn", [
    "currentPathDisplay",
    "settingsPathDisplay",
  ]);

  var settingsTabs = document.querySelectorAll(".settings-tab");
  var settingsTabContents = document.querySelectorAll(".settings-tab-content");
  for (var sti = 0; sti < settingsTabs.length; sti++) {
    (function (tab) {
      tab.onclick = function () {
        var target = tab.getAttribute("data-stab");
        for (var j = 0; j < settingsTabs.length; j++)
          settingsTabs[j].classList.remove("active");
        for (var j = 0; j < settingsTabContents.length; j++)
          settingsTabContents[j].classList.remove("active");
        tab.classList.add("active");
        document.getElementById("settingsTabTitle").textContent =
          tab.getAttribute("data-title");
        document.getElementById("settingsTabDesc").textContent =
          tab.getAttribute("data-desc");
        document
          .querySelector("#settingsTabIcon use")
          .setAttribute("href", "#i-" + tab.getAttribute("data-icon"));
        document.querySelector(".settings-body").scrollTop = 0;
        var contentEl = document.querySelector(
          '.settings-tab-content[data-stab="' + target + '"]'
        );
        if (contentEl) contentEl.classList.add("active");
        if (target === "binds") loadBinds();
      };
    })(settingsTabs[sti]);
  }

  var bindKeyBtn = document.getElementById("bindKeyBtn");
  var bindAction = document.getElementById("bindAction");
  var bindCommandInput = document.getElementById("bindCommandInput");
  var bindSaveBtn = document.getElementById("bindSaveBtn");
  var bindList = document.getElementById("bindList");

  // What the game calls the keys that do not write a letter or a number.
  var BIND_KEYS = {
    Space: "SPACE", Enter: "ENTER", Backspace: "BACKSPACE",
    ShiftLeft: "SHIFT", ShiftRight: "SHIFT",
    ControlLeft: "CTRL", ControlRight: "CTRL",
    AltLeft: "ALT", AltRight: "ALT", CapsLock: "CAPSLOCK",
    ArrowUp: "UPARROW", ArrowDown: "DOWNARROW",
    ArrowLeft: "LEFTARROW", ArrowRight: "RIGHTARROW",
    Insert: "INS", Delete: "DEL", PageUp: "PGUP", PageDown: "PGDN",
    Home: "HOME", End: "END",
    Numpad0: "KP_INS", Numpad1: "KP_END", Numpad2: "KP_DOWNARROW",
    Numpad3: "KP_PGDN", Numpad4: "KP_LEFTARROW", Numpad5: "KP_5",
    Numpad6: "KP_RIGHTARROW", Numpad7: "KP_HOME", Numpad8: "KP_UPARROW",
    Numpad9: "KP_PGUP", NumpadDecimal: "KP_DEL", NumpadEnter: "KP_ENTER",
    NumpadAdd: "KP_PLUS", NumpadSubtract: "KP_MINUS",
    NumpadMultiply: "KP_STAR", NumpadDivide: "KP_SLASH",
  };
  var BIND_KEY_WORDS = {
    UPARROW: "Up Arrow", DOWNARROW: "Down Arrow", LEFTARROW: "Left Arrow",
    RIGHTARROW: "Right Arrow", INS: "Insert", DEL: "Delete",
    PGUP: "Page Up", PGDN: "Page Down", CAPSLOCK: "Caps Lock",
    KP_INS: "Numpad 0", KP_END: "Numpad 1", KP_DOWNARROW: "Numpad 2",
    KP_PGDN: "Numpad 3", KP_LEFTARROW: "Numpad 4", KP_5: "Numpad 5",
    KP_RIGHTARROW: "Numpad 6", KP_HOME: "Numpad 7", KP_UPARROW: "Numpad 8",
    KP_PGUP: "Numpad 9", KP_DEL: "Numpad .", KP_ENTER: "Numpad Enter",
    KP_PLUS: "Numpad +", KP_MINUS: "Numpad -", KP_STAR: "Numpad *",
    KP_SLASH: "Numpad /", MOUSE4: "Mouse 4", MOUSE5: "Mouse 5",
  };
  // What most of these do before anybody changes the controls.
  var BIND_USED =
    " W A S D Q E R F G C Z X V T Y 1 2 3 4 5 SPACE SHIFT CTRL ALT ENTER ";
  var BIND_ACTIONS = [
    ["Show or hide the frame rate", "toggle com_drawfps_pc 1 0"],
    ["Show or hide your ping", "toggle trapshack_drawPing 1 0"],
    ["Show or hide the Zombies info", "toggle trapshack_zombieInfo 1 0"],
    ["Test how smoothly the game runs", "frame_test"],
    ["Switch the view: 80, 100 or 120", "toggle cg_fov_default 80 100 120"],
    ["Let friends in, or stop", "friends_open"],
    ["Mute everyone", "muteall"],
    ["Unmute everyone", "unmuteall"],
    ["Say \"gg\" in the chat", "say gg"],
  ];
  var OTHER_COMMAND = "other";
  var bindKey = "";

  function bindKeyWords(key) {
    var upper = String(key).toUpperCase();
    if (BIND_KEY_WORDS[upper]) return BIND_KEY_WORDS[upper];
    if (upper.length < 2 || /^F[0-9]+$/.test(upper)) return upper;
    return upper.charAt(0) + upper.slice(1).toLowerCase();
  }
  function bindActionWords(command) {
    for (var i = 0; i < BIND_ACTIONS.length; i++)
      if (BIND_ACTIONS[i][1].toLowerCase() === String(command).toLowerCase())
        return BIND_ACTIONS[i][0];
    return "";
  }
  function showBindKey(key) {
    bindKey = key;
    bindKeyBtn.classList.remove("is-waiting");
    bindKeyBtn.textContent = key ? bindKeyWords(key) : "Choose a Key";
  }
  function showBindAction(command) {
    var known = bindActionWords(command);
    bindAction.value = !command || known ? command : OTHER_COMMAND;
    if (bindAction.selectedIndex < 0) bindAction.selectedIndex = 0;
    bindCommandInput.value = known ? "" : command;
    bindCommandInput.hidden = bindAction.value !== OTHER_COMMAND;
  }
  function takeBindKey(key) {
    window.removeEventListener("keydown", onBindKey, true);
    window.removeEventListener("mousedown", onBindMouse, true);
    showBindKey(key);
  }
  function onBindKey(e) {
    e.preventDefault();
    e.stopImmediatePropagation();
    if (e.key === "Escape") return takeBindKey(bindKey);
    var key = BIND_KEYS[e.code] || "";
    if (!key && /^F([1-9]|1[0-2])$/.test(e.code)) key = e.code;
    if (!key && /^[a-z0-9]$/i.test(e.key)) key = e.key.toUpperCase();
    if (!key && /^Digit[0-9]$/.test(e.code)) key = e.code.slice(5);
    if (key) takeBindKey(key);
    else bindKeyBtn.textContent = "Try Another Key";
  }
  function onBindMouse(e) {
    if (e.button === 3 || e.button === 4) {
      e.preventDefault();
      takeBindKey("MOUSE" + (e.button + 1));
    } else if (!bindKeyBtn.contains(e.target)) {
      takeBindKey(bindKey);
    }
  }
  if (bindKeyBtn) {
    bindKeyBtn.onclick = function () {
      if (bindKeyBtn.classList.contains("is-waiting")) return;
      bindKeyBtn.classList.add("is-waiting");
      bindKeyBtn.textContent = "Press a Key";
      window.addEventListener("keydown", onBindKey, true);
      window.addEventListener("mousedown", onBindMouse, true);
    };
    [["Choose what it does", ""]]
      .concat(BIND_ACTIONS, [["Another command", OTHER_COMMAND]])
      .forEach(function (item) {
        bindAction.appendChild(new Option(item[0], item[1]));
      });
    bindAction.onchange = function () {
      bindCommandInput.hidden = bindAction.value !== OTHER_COMMAND;
      if (!bindCommandInput.hidden) bindCommandInput.focus();
    };
  }

  function loadBinds() {
    if (!bindList) return;
    bindList.innerHTML = "";
    var binds = [];
    try {
      var ex = getExternal();
      if (ex && ex.readBinds) binds = JSON.parse(ex.readBinds() || "[]");
    } catch (e) {}
    if (!binds.length) {
      var empty = document.createElement("div");
      empty.className = "bind-empty";
      empty.textContent = "No keys yet. Choose a key above and what it does.";
      bindList.appendChild(empty);
      return;
    }
    for (var bi = 0; bi < binds.length; bi++) {
      (function (bind) {
        var row = document.createElement("div");
        row.className = "bind-row";
        var key = document.createElement("span");
        key.className = "bind-row-key";
        key.textContent = bindKeyWords(bind.key);
        var command = document.createElement("span");
        command.className = "bind-row-command";
        command.textContent = bindActionWords(bind.command) || bind.command;
        var actions = document.createElement("div");
        actions.className = "bind-row-actions";
        var edit = document.createElement("button");
        edit.type = "button";
        edit.className = "btn";
        edit.textContent = "Edit";
        edit.onclick = function () {
          showBindKey(bind.key);
          showBindAction(bind.command);
          bindAction.focus();
        };
        var remove = document.createElement("button");
        remove.type = "button";
        remove.className = "btn btn-danger";
        remove.textContent = "Remove";
        remove.onclick = function () {
          try {
            var ex = getExternal();
            if (ex && ex.removeBind && ex.removeBind(bind.key) === "ok")
              loadBinds();
            else showMessage("Key binds", "This key could not be removed. Close the game and try again.");
          } catch (e) {
            showMessage("Key binds", "This key could not be removed. Close the game and try again.");
          }
        };
        actions.appendChild(edit);
        actions.appendChild(remove);
        row.appendChild(key);
        row.appendChild(command);
        row.appendChild(actions);
        bindList.appendChild(row);
      })(binds[bi]);
    }
  }

  function saveBind() {
    var key = bindKey;
    var command =
      bindAction.value === OTHER_COMMAND
        ? bindCommandInput.value.trim()
        : bindAction.value;
    if (!key || !command) {
      showMessage("Key binds", "Choose a key and what it does first.");
      return;
    }
    try {
      var ex = getExternal();
      var result = ex && ex.saveBind ? ex.saveBind(key, command) : "error";
      if (result === "invalid_key") {
        showMessage(
          "Key binds",
          "The game cannot use this key. Choose another one."
        );
        return;
      }
      if (result === "invalid_command") {
        showMessage(
          "Key binds",
          "Leave quotes out of the command."
        );
        return;
      }
      if (result !== "ok") {
        showMessage("Key binds", "This key could not be saved. Close the game and try again.");
        return;
      }
      showBindKey("");
      showBindAction("");
      loadBinds();
      if (BIND_USED.indexOf(" " + key.toUpperCase() + " ") !== -1)
        window.T7.toast(
          bindKeyWords(key) + " is a busy key",
          "The game uses it too. If something stops working, remove it here."
        );
    } catch (e) {
      showMessage("Key binds", "This key could not be saved. Close the game and try again.");
    }
  }

  if (bindSaveBtn) bindSaveBtn.onclick = saveBind;
  if (bindCommandInput) {
    bindCommandInput.onkeydown = function (e) {
      if (e.key === "Enter" || e.keyCode === 13) saveBind();
    };
  }

  var diagnosticsResults = document.getElementById("diagnosticsResults");
  var diagnosticsRunBtn = document.getElementById("diagnosticsRunBtn");
  var diagnosticsState = document.getElementById("diagnosticsState");

  function showCheckState(text, bad) {
    if (!diagnosticsState) return;
    diagnosticsState.textContent = text;
    diagnosticsState.classList.toggle("is-bad", bad);
  }
  // What the button next to a problem does.
  var CHECK_FIXES = {
    folder: [
      "Choose Folder",
      function () {
        document.getElementById("setPathBtn").click();
      },
    ],
    steam: [
      "Open Steam",
      function () {
        getExternal().openSteam(true);
        setTimeout(runDiagnostics, 10000);
      },
    ],
    refreshRate: [
      "Fix It",
      function () {
        getExternal().useBestRefreshRate();
        setTimeout(runDiagnostics, 300);
      },
    ],
    twoCores: [
      "Fix It",
      function () {
        document.getElementById("settingsTwoCores").click();
        setTimeout(runDiagnostics, 300);
      },
    ],
  };

  function runDiagnostics() {
    if (!diagnosticsResults) return;
    diagnosticsResults.innerHTML =
      '<div class="diagnostics-empty">Checking installation...</div>';
    if (diagnosticsRunBtn) {
      diagnosticsRunBtn.disabled = true;
      diagnosticsRunBtn.textContent = "Checking...";
    }
    showCheckState("Checking", false);
    window.setTimeout(function () {
      try {
        var ex = getExternal();
        if (!ex) throw new Error("Native launcher bridge is unavailable");
        var report = JSON.parse(ex.runDiagnostics() || "{}");
        diagnosticsResults.innerHTML = "";
        var checks = report.checks || [];
        var problems = 0;
        checks.forEach(function (check) {
          var good = check.status === "ok";
          if (!good) problems++;
          var item = document.createElement("div");
          item.className = "diagnostic-item " + (check.status || "warning");
          var marker = document.createElement("span");
          marker.className = "diagnostic-marker";
          marker.textContent = good ? "OK" : "!";
          var text = document.createElement("div");
          text.className = "diagnostic-text";
          var name = document.createElement("div");
          name.className = "diagnostic-name";
          name.textContent = check.name || "Check";
          var details = document.createElement("div");
          details.className = "diagnostic-details";
          details.textContent = check.details || "";
          text.appendChild(name);
          text.appendChild(details);
          item.appendChild(marker);
          item.appendChild(text);
          var fix = CHECK_FIXES[check.fix];
          if (fix) {
            var act = document.createElement("button");
            act.type = "button";
            act.className = "btn btn-primary";
            act.textContent = fix[0];
            act.onclick = fix[1];
            item.appendChild(act);
          }
          diagnosticsResults.appendChild(item);
        });
        var paths = document.createElement("div");
        paths.className = "diagnostics-paths";
        paths.textContent =
          "Game: " +
          (report.gamePath || "Unknown") +
          " | Data: " +
          (report.appDataPath || "Unknown");
        diagnosticsResults.appendChild(paths);
        showCheckState(
          !problems
            ? "All good"
            : problems === 1
              ? "1 thing to look at"
              : problems + " things to look at",
          !!problems
        );
      } catch (e) {
        diagnosticsResults.innerHTML =
          '<div class="diagnostics-empty">The check could not run. Close TrapShack and open it again.</div>';
        showCheckState("Failed", true);
      } finally {
        if (diagnosticsRunBtn) {
          diagnosticsRunBtn.disabled = false;
          diagnosticsRunBtn.textContent = "Run check";
        }
      }
    }, 0);
  }

  if (diagnosticsRunBtn) diagnosticsRunBtn.onclick = runDiagnostics;
  // Whoever opens this page has a problem, so look for it right away.
  document
    .querySelector('.settings-tab[data-stab="diagnostics"]')
    .addEventListener("click", runDiagnostics);

  var diagnosticsRepairWorkshopBtn = document.getElementById(
    "diagnosticsRepairWorkshopBtn"
  );
  if (diagnosticsRepairWorkshopBtn) {
    diagnosticsRepairWorkshopBtn.onclick = function () {
      try {
        if (getExternal().repairWorkshopFolders() === "ok") {
          window.T7.toast("Folders repaired", "All folders for maps and mods are there.");
          runDiagnostics();
        } else {
          showMessage(
            "Repair folders",
            "Windows did not allow a new folder. Close the game, then start TrapShack as administrator once and try again."
          );
        }
      } catch (e) {
        showMessage("Repair folders", "The folders could not be repaired. Close TrapShack, open it again and try once more.");
      }
    };
  }

  var diagnosticsVerifyBtn = document.getElementById("diagnosticsVerifyBtn");
  if (diagnosticsVerifyBtn) {
    diagnosticsVerifyBtn.onclick = function () {
      var verifyBtn = document.getElementById("verifyBtn");
      if (verifyBtn) verifyBtn.click();
    };
  }

  var diagnosticsClearProfileBtn = document.getElementById(
    "diagnosticsClearProfileBtn"
  );
  if (diagnosticsClearProfileBtn) {
    diagnosticsClearProfileBtn.onclick = function () {
      showConfirm(
        "Clear profile data",
        "Start the game fresh? Your stats, settings and key binds are removed. A backup is saved first, so you can get them back under Profile Backups.",
        function () {
          try {
            var result = getExternal().clearProfileData();
            if (result === "game_running")
              showMessage(
                "Clear profile data",
                "Close the game before clearing profile data."
              );
            else if (result === "ok") {
              loadBinds();
              loadProfileBackups();
              window.T7.toast(
                "Profile cleared",
                "The game starts fresh next time. The old profile is under Profile Backups."
              );
              runDiagnostics();
            } else
              showMessage(
                "Clear profile data",
                result === "backup_failed"
                  ? "A backup could not be saved, so nothing was removed."
                  : "The profile could not be removed. Close the game and try again."
              );
          } catch (e) {
            showMessage(
              "Clear profile data",
              "The profile could not be removed. Close the game and try again."
            );
          }
        }
      );
    };
  }

  function addStorageRow(container, label, value, action) {
    var row = document.createElement("div");
    row.className = "storage-row";
    var name = document.createElement("div");
    name.className = "diagnostic-name";
    name.textContent = label;
    row.appendChild(name);
    var size = document.createElement("div");
    size.className = "diagnostic-details";
    size.textContent = value;
    row.appendChild(size);
    if (action) row.appendChild(action);
    container.appendChild(row);
  }

  var storageResults = document.getElementById("storageResults");
  function checkStorage() {
    if (!storageResults) return;
    storageResults.innerHTML =
      '<div class="diagnostics-empty">Checking storage...</div>';
    window.setTimeout(function () {
      try {
        var usage = JSON.parse(getExternal().getStorageUsage() || "{}");
        storageResults.innerHTML = "";
        addStorageRow(
          storageResults,
          "Crash reports",
          usage.crashCount +
            " files, " +
            usage.crashSize +
            " (" +
            usage.oldCrashCount +
            " older than 7 days, " +
            usage.oldCrashSize +
            ")"
        );
        addStorageRow(storageResults, "Logs", usage.logsSize);
        addStorageRow(storageResults, "Profile backups", usage.backupsSize);
        var items = usage.items || [];
        for (var si = 0; si < items.length; si++)
          addStorageRow(storageResults, items[si].name, items[si].size);
      } catch (e) {
        storageResults.innerHTML =
          '<div class="diagnostics-empty">Storage could not be checked.</div>';
      }
    }, 0);
  }

  var storageCheckBtn = document.getElementById("storageCheckBtn");
  if (storageCheckBtn) storageCheckBtn.onclick = checkStorage;

  var storageCleanBtn = document.getElementById("storageCleanBtn");
  if (storageCleanBtn) {
    storageCleanBtn.onclick = function () {
      showConfirm(
        "Delete Crash Reports",
        "Delete crash reports older than 7 days? Recent ones are kept in case you still need to send them.",
        function () {
          try {
            var parts = (getExternal().deleteOldCrashReports() || "0").split(
              " "
            );
            var count = parseInt(parts[0], 10) || 0;
            window.T7.toast(
              "Crash reports",
              count
                ? "Deleted " +
                    count +
                    " crash reports, freeing " +
                    parts.slice(1).join(" ") +
                    "."
                : "There were no crash reports older than 7 days."
            );
            checkStorage();
          } catch (e) {
            showMessage(
              "Delete Crash Reports",
              "They could not be deleted. Close the game and try again."
            );
          }
        },
        "Delete"
      );
    };
  }

  var profileBackupList = document.getElementById("profileBackupList");
  function loadProfileBackups() {
    if (!profileBackupList) return;
    var backups = [];
    try {
      backups = JSON.parse(getExternal().listProfileBackups() || "[]");
    } catch (e) {}
    profileBackupList.innerHTML = "";
    if (!backups.length) {
      profileBackupList.innerHTML =
        '<div class="diagnostics-empty">No backups yet.</div>';
      return;
    }
    for (var bi = 0; bi < backups.length; bi++) {
      var restoreBtn = document.createElement("button");
      restoreBtn.type = "button";
      restoreBtn.className = "btn";
      restoreBtn.textContent = "Restore";
      restoreBtn.onclick = (function (file) {
        return function () {
          showConfirm(
            "Restore Profile",
            "Replace trapshack_players with " +
              file +
              "? Your current profile is backed up first.",
            function () {
              var result = "error";
              try {
                result = getExternal().restoreProfileBackup(file);
              } catch (e) {}
              if (result === "game_running")
                showMessage(
                  "Restore Profile",
                  "Close the game before restoring a profile."
                );
              else if (result === "ok") {
                loadBinds();
                window.T7.toast("Profile restored", "The game uses it from the next start.");
              } else
                showMessage(
                  "Restore Profile",
                  result === "backup_failed"
                    ? "Your current profile could not be backed up, so nothing was changed."
                    : "The profile could not be restored from this backup."
                );
              loadProfileBackups();
            },
            "Restore"
          );
        };
      })(backups[bi].file);
      addStorageRow(
        profileBackupList,
        backups[bi].file,
        backups[bi].size,
        restoreBtn
      );
    }
  }

  var profileBackupBtn = document.getElementById("profileBackupBtn");
  if (profileBackupBtn) {
    profileBackupBtn.onclick = function () {
      var file = "error";
      try {
        file = getExternal().backUpProfile();
      } catch (e) {}
      if (file && file !== "error")
        window.T7.toast("Profile backed up", "Saved as " + file + ".");
      else
        showMessage(
          "Back up profile",
          file
            ? "The backup could not be saved. Check the free space on your drive."
            : "There is nothing to back up yet. Play once first."
        );
      loadProfileBackups();
    };
  }

  var profileBackupsFolderBtn = document.getElementById(
    "profileBackupsFolderBtn"
  );
  if (profileBackupsFolderBtn) {
    profileBackupsFolderBtn.onclick = function () {
      try {
        getExternal().openBackupsFolder();
      } catch (e) {}
    };
  }

  loadProfileBackups();

  var SETTINGS_DEFAULTS = {
    closeLauncher: true,
    backgroundVideo: true,
    autoRefresh: true,
    reducedMotion: false,
    assetLimits: true,
    reduceStutter: false,
    skipIntro: false,
    skipAllIntros: false,
    vsync: false,
    drawFps: false,
    smoothFramerate: false,
    unlockGfx: false,
    fullVram: false,
    twoCores: true,
  };

  var ASSET_POOL_DEFAULTS = {
    ap_physpreset: 0x113,
    ap_physconstraints: 0x80,
    ap_destructibledef: 0x80,
    ap_xanim: 0x6270,
    ap_xmodel: 0x2c00,
    ap_xmodelmesh: 0x8c00,
    ap_material: 0x5800,
    ap_computeshaderset: 0x100,
    ap_techset: 0x400,
    ap_image: 0xc000,
    ap_sound: 0x20,
    ap_sound_patch: 0x10,
    ap_col_map: 0x2,
    ap_com_map: 0x2,
    ap_game_map: 0x2,
    ap_map_ents: 0x2,
    ap_gfx_map: 0x2,
    ap_lightdef: 0x20,
    ap_lensflaredef: 0x46,
    ap_ui_map: 0x00,
    ap_font: 0x10,
    ap_fonticon: 0x10,
    ap_localize: 0x6400,
    ap_weapon: 0x600,
    ap_weapondef: 0x00,
    ap_weaponvariant: 0x00,
    ap_weaponfull: 0x00,
    ap_cgmediatable: 0x5,
    ap_playersoundstable: 0x10,
    ap_playerfxtable: 0x10,
    ap_sharedweaponsounds: 0x40,
    ap_attachment: 0x80,
    ap_attachmentunique: 0x864,
    ap_weaponcamo: 0x200,
    ap_customizationtable: 0x8,
    ap_customizationtable_feimages: 0x8,
    ap_customizationtablecolor: 0x400,
    ap_snddriverglobals: 0x1,
    ap_fx: 0x7d0,
    ap_tagfx: 0x40,
    ap_klf: 0x46,
    ap_impactsfxtable: 0x100,
    ap_impactsoundstable: 0x40,
    ap_player_character: 0x8,
    ap_aitype: 0x60,
    ap_character: 0x96,
    ap_xmodelalias: 0x30,
    ap_rawfile: 0x1388,
    ap_stringtable: 0xdc,
    ap_structuredtable: 0x69,
    ap_leaderboarddef: 0x100,
    ap_ddl: 0x40,
    ap_glasses: 0x2,
    ap_texturelist: 0x8,
    ap_scriptparsetree: 0x47e,
    ap_keyvaluepairs: 0x40,
    ap_vehicle: 0x40,
    ap_addon_map_ents: 0x1,
    ap_tracer: 0x64,
    ap_slug: 0x5,
    ap_surfacefxtable: 0x40,
    ap_surfacesounddef: 0x100,
    ap_footsteptable: 0x20,
    ap_entityfximpacts: 0x100,
    ap_entitysoundimpacts: 0x100,
    ap_zbarrier: 0x10,
    ap_vehiclefxdef: 0x20,
    ap_vehiclesounddef: 0x20,
    ap_typeinfo: 0x00,
    ap_scriptbundle: 0x400,
    ap_scriptbundlelist: 0x40,
    ap_rumble: 0x118,
    ap_bulletpenetration: 0x1,
    ap_locdmgtable: 0x1,
    ap_aimtable: 0xc,
    ap_animselectortable: 0x40,
    ap_animmappingtable: 0x40,
    ap_animstatemachine: 0x40,
    ap_behaviortree: 0x40,
    ap_behaviorstatemachine: 0x80,
    ap_ttf: 0x30,
    ap_sanim: 0x400,
    ap_lightdescription: 0x226,
    ap_shellshock: 0x40,
    ap_xcam: 0x214,
    ap_bgcache: 0x20,
    ap_texturecombo: 0x10,
    ap_flametable: 0x10,
    ap_bitfield: 0x34,
    ap_attachmentcosmeticvariant: 0x280,
    ap_maptable: 0x19,
    ap_maptableloadingimages: 0x19,
    ap_medal: 0x300,
    ap_medaltable: 0x20,
    ap_objective: 0x100,
    ap_objectivelist: 0x40,
    ap_umbra_tome: 0x00,
    ap_navmesh: 0x2,
    ap_navvolume: 0x2,
    ap_binaryhtml: 0x800,
    ap_laser: 0x32,
    ap_beam: 0x32,
    ap_streamerhint: 0x32,
  };

  function loadAllSettings() {
    var settings = {};
    try {
      var stored = localStorage.getItem("trapshack_settings");
      if (stored) settings = JSON.parse(stored);
    } catch (e) {}
    try {
      var ex = getExternal();
      var nativeSettings =
        ex && ex.readLauncherSettings ? ex.readLauncherSettings() : "";
      if (nativeSettings) settings = JSON.parse(nativeSettings);
    } catch (e) {}
    var merged = {};
    for (var k in SETTINGS_DEFAULTS) {
      merged[k] = settings.hasOwnProperty(k)
        ? settings[k]
        : SETTINGS_DEFAULTS[k];
    }
    return merged;
  }

  function saveAllSettings(settings) {
    var data = JSON.stringify(settings);
    try {
      localStorage.setItem("trapshack_settings", data);
    } catch (e) {}
    try {
      var ex = getExternal();
      if (ex && ex.saveLauncherSettings) ex.saveLauncherSettings(data);
    } catch (e) {}
  }

  function getSetting(key) {
    var s = loadAllSettings();
    return s.hasOwnProperty(key) ? s[key] : SETTINGS_DEFAULTS[key];
  }

  function setSetting(key, value) {
    var s = loadAllSettings();
    s[key] = value;
    saveAllSettings(s);
  }

  function applySettingsToUI() {
    var s = loadAllSettings();
    if (document.body) {
      if (s.reducedMotion) document.body.classList.add("reduced-motion");
      else document.body.classList.remove("reduced-motion");
    }
    var allToggles = document.querySelectorAll(
      ".settings-toggle[data-setting]"
    );
    for (var i = 0; i < allToggles.length; i++) {
      var key = allToggles[i].getAttribute("data-setting");
      if (s[key]) {
        allToggles[i].classList.add("active");
      } else {
        allToggles[i].classList.remove("active");
      }
    }
  }

  var allSettingToggles = document.querySelectorAll(
    ".settings-toggle[data-setting]"
  );
  for (var ti = 0; ti < allSettingToggles.length; ti++) {
    (function (toggle) {
      toggle.onclick = function () {
        toggle.classList.toggle("active");
        var key = toggle.getAttribute("data-setting");
        var isActive = toggle.classList.contains("active");
        setSetting(key, isActive);
        onSettingChanged(key, isActive);
      };
    })(allSettingToggles[ti]);
  }

  var settingsWarned = false;
  function saveGameSetting(key, value) {
    var result = "error";
    try {
      result = getExternal().setGameSetting(key, String(value));
    } catch (e) {}
    if (result === "ok" || settingsWarned) return;
    settingsWarned = true;
    showMessage(
      "Settings",
      result === "no_config"
        ? "Start the game once first. It creates the file these settings are saved in."
        : "The setting could not be saved. Close the game and try again."
    );
  }

  function onSettingChanged(key, value) {
    if (key === "reducedMotion" || key === "backgroundVideo")
      document.dispatchEvent(new CustomEvent("t7-effects"));
    if (key === "reducedMotion" && document.body) {
      if (value) document.body.classList.add("reduced-motion");
      else document.body.classList.remove("reduced-motion");
    }
    try {
      var ex = getExternal();
      if (!ex) return;
      if (key === "reduceStutter" && ex.toggleReduceStutter) {
        ex.toggleReduceStutter(value ? "1" : "0");
        loadGameSettings();
      } else if (key === "skipIntro" && ex.toggleSkipIntro) {
        ex.toggleSkipIntro(value ? "1" : "0");
        loadGameSettings();
      } else if (key === "skipAllIntros" && ex.toggleSkipAllIntros) {
        ex.toggleSkipAllIntros(value ? "1" : "0");
        loadGameSettings();
      } else if (key === "vsync") {
        saveGameSetting("Vsync", value ? "1" : "0");
      } else if (key === "drawFps") {
        saveGameSetting("DrawFPS", value ? "1" : "0");
      } else if (key === "smoothFramerate") {
        saveGameSetting("SmoothFramerate", value ? "1" : "0");
      } else if (key === "unlockGfx") {
        saveGameSetting("RestrictGraphicsOptions", value ? "0" : "1");
      } else if (key === "twoCores") {
        saveGameSetting("SerializeRender", value ? "0" : "2");
      } else if (key === "fullVram") {
        if (value) {
          saveGameSetting("VideoMemory", "1");
          saveGameSetting("StreamMinResident", "0");
        } else {
          saveGameSetting("VideoMemory", "0.75");
          saveGameSetting("StreamMinResident", "1");
        }
      } else if (key === "assetLimits") {
        saveGameSetting("asset_limits_enabled", value ? "1" : "0");
        // An older version had a second switch for the same thing.
        if (value) saveGameSetting("disable_asset_pools", "0");
        showPoolState();
      }
    } catch (e) {}
  }

  applySettingsToUI();

  // `clean` gives the value to save, or nothing when it makes no sense.
  function setupSettingsInput(inputId, configKey, hint, clean) {
    var input = document.getElementById(inputId);
    if (!input) return;
    input.onchange = function () {
      var value = clean(input.value.trim());
      if (value === null) {
        window.T7.toast("Not saved", hint);
        loadGameSettings();
        return;
      }
      input.value = value;
      saveGameSetting(configKey, value);
    };
  }

  function wholeNumber(min, max) {
    return function (text) {
      if (!/^\d+$/.test(text)) return null;
      return String(Math.min(Math.max(parseInt(text, 10), min), max));
    };
  }

  // What the monitor can show, from the largest to the smallest.
  var displayModes = {};
  try {
    displayModes = JSON.parse(getExternal().displayModes());
  } catch (e) {}
  var resolutionSelect = document.getElementById("settingsResolution");
  var refreshSelect = document.getElementById("settingsRefreshRate");
  // A value from the file that is not in the list stays a choice.
  function fillSelect(select, values, chosen, label) {
    chosen = chosen || "";
    if (values.indexOf(chosen) < 0) values = [chosen].concat(values);
    select.replaceChildren.apply(
      select,
      values.map(function (value) {
        return new Option(label(value), value, false, value === chosen);
      })
    );
  }
  function showDisplay(size, rate) {
    size = (size || "").toLowerCase();
    fillSelect(resolutionSelect, Object.keys(displayModes), size, function (value) {
      return value ? value.replace("x", " x ") : "Not set yet";
    });
    fillSelect(
      refreshSelect,
      (displayModes[resolutionSelect.value] || []).map(String),
      rate,
      function (value) {
        return value ? value + " Hz" : "Not set yet";
      }
    );
  }
  showDisplay();
  resolutionSelect.onchange = function () {
    var size = resolutionSelect.value;
    var rates = (displayModes[size] || []).map(String);
    saveGameSetting("WindowSize", size);
    if (rates.length && rates.indexOf(refreshSelect.value) < 0)
      saveGameSetting("RefreshRate", rates[0]);
    loadGameSettings();
  };
  refreshSelect.onchange = function () {
    saveGameSetting("RefreshRate", refreshSelect.value);
  };
  setupSettingsInput(
    "settingsFpsLimit",
    "MaxFPS",
    "The frame limit is a number. 0 means no limit.",
    wholeNumber(0, 1000)
  );
  var fovInput = document.getElementById("settingsFov");
  function showFov() {
    var value = Number(fovInput.value);
    document.getElementById("settingsFovValue").textContent = value;
    fovInput.style.setProperty("--at", ((value - 65) / 55) * 100 + "%");
  }
  fovInput.oninput = showFov;
  fovInput.onchange = function () {
    saveGameSetting("FOV", fovInput.value);
  };
  showFov();
  setupSettingsInput(
    "settingsMaxLatency",
    "MaxFrameLatency",
    "The frame latency is a number from 1 to 4.",
    wholeNumber(1, 4)
  );

  var displayModeSelect = document.getElementById("settingsDisplayMode");
  if (displayModeSelect) {
    displayModeSelect.onchange = function () {
      saveGameSetting("FullScreenMode", displayModeSelect.value);
    };
  }

  var networkPwInput = document.getElementById("settingsNetworkPassword");
  if (networkPwInput) {
    networkPwInput.onchange = function () {
      saveGameSetting("networkpassword", networkPwInput.value);
    };
  }

  var netPasswordInput = document.getElementById("settingsNetPassword");
  // The home page has the same one.
  var homePasswordInput = document.getElementById("homeNetPassword");
  function showNetPassword(value) {
    netPasswordInput.value = value;
    homePasswordInput.value = value;
  }
  netPasswordInput.onchange = homePasswordInput.onchange = function () {
    showNetPassword(this.value);
    saveGameSetting("netpassword", this.value);
  };

  var hostDownloadsSelect = document.getElementById("settingsHostDownloads");
  if (hostDownloadsSelect) {
    hostDownloadsSelect.onchange = function () {
      saveGameSetting("hostDownloads", hostDownloadsSelect.value);
    };
  }

  var workshopRetryInput = document.getElementById("settingsWorkshopRetry");
  if (workshopRetryInput) {
    workshopRetryInput.onchange = function () {
      try {
        var val = parseInt(workshopRetryInput.value, 10);
        if (isNaN(val) || val < 1) val = 1;
        if (val > 1000) val = 1000;
        workshopRetryInput.value = val;
        saveGameSetting("workshop_retry_attempts", String(val));
      } catch (e) {}
    };
  }

  var workshopTimeoutInput = document.getElementById("settingsWorkshopTimeout");
  if (workshopTimeoutInput) {
    workshopTimeoutInput.onchange = function () {
      try {
        var val = parseInt(workshopTimeoutInput.value, 10);
        if (isNaN(val) || val < 60) val = 60;
        if (val > 3600) val = 3600;
        workshopTimeoutInput.value = val;
        saveGameSetting("workshop_timeout", String(val));
      } catch (e) {}
    };
  }

  // Asset pool input handlers
  var allPoolInputs = document.querySelectorAll(".asset-pool-input");
  for (var pi = 0; pi < allPoolInputs.length; pi++) {
    (function (input) {
      input.onchange = function () {
        try {
          var val = parseInt(input.value, 10);
          var minVal = parseInt(input.getAttribute("min"), 10) || 64;
          var poolKey = input.getAttribute("data-pool");
          if (isNaN(val) || val < minVal) val = minVal;
          if (val > 65536) val = 65536;
          input.value = val;
          saveGameSetting(poolKey, String(val));
        } catch (e) {}
      };
    })(allPoolInputs[pi]);
  }

  function showPoolState() {
    document
      .getElementById("assetPoolsFieldset")
      .classList.toggle("disabled", !getSetting("assetLimits"));
  }
  showPoolState();

  var applyPresetBtn = document.getElementById("settingsApplyPresetBtn");
  if (applyPresetBtn) {
    applyPresetBtn.onclick = function () {
      var presetSelect = document.getElementById("settingsGraphicsPreset");
      if (!presetSelect || !presetSelect.value) return;
      try {
        var ex = getExternal();
        if (ex && ex.applyGraphicsPreset) {
          var result = ex.applyGraphicsPreset(presetSelect.value);
          if (result === "ok") {
            window.T7.toast("Preset applied", "It is on from the next start of the game.");
            loadGameSettings();
          } else {
            showMessage(
              "Graphics preset",
              result === "no_config"
                ? "Start the game once first. It creates the file these settings are saved in."
                : "The preset could not be saved. Close the game and try again."
            );
          }
        }
      } catch (e) {}
    };
  }

  function loadGameSettings() {
    try {
      var ex = getExternal();
      if (!ex || !ex.getGameSettings) return;
      var json = ex.getGameSettings();
      if (!json) return;
      var s = typeof json === "string" ? JSON.parse(json) : json;
      if (!s) return;

      if (s.FullScreenMode !== undefined && displayModeSelect)
        displayModeSelect.value = String(s.FullScreenMode);
      showDisplay(s.WindowSize, s.RefreshRate && String(s.RefreshRate));
      if (s.Vsync !== undefined) {
        setSetting("vsync", s.Vsync === "1" || s.Vsync === 1);
        var vt = document.getElementById("settingsVsync");
        if (vt) {
          if (s.Vsync === "1" || s.Vsync === 1) vt.classList.add("active");
          else vt.classList.remove("active");
        }
      }

      if (s.MaxFPS !== undefined) {
        var el = document.getElementById("settingsFpsLimit");
        if (el) el.value = s.MaxFPS;
      }
      if (s.FOV !== undefined) {
        fovInput.value = s.FOV;
        showFov();
      }
      if (s.DrawFPS !== undefined) {
        setSetting("drawFps", s.DrawFPS === "1" || s.DrawFPS === 1);
        var dt = document.getElementById("settingsDrawFps");
        if (dt) {
          if (s.DrawFPS === "1" || s.DrawFPS === 1) dt.classList.add("active");
          else dt.classList.remove("active");
        }
      }
      if (s.SmoothFramerate !== undefined) {
        setSetting(
          "smoothFramerate",
          s.SmoothFramerate === "1" || s.SmoothFramerate === 1
        );
        var sf = document.getElementById("settingsSmoothFramerate");
        if (sf) {
          if (s.SmoothFramerate === "1" || s.SmoothFramerate === 1)
            sf.classList.add("active");
          else sf.classList.remove("active");
        }
      }

      if (s.RestrictGraphicsOptions !== undefined) {
        var unlocked =
          s.RestrictGraphicsOptions === "0" || s.RestrictGraphicsOptions === 0;
        setSetting("unlockGfx", unlocked);
        var ut = document.getElementById("settingsUnlockGfx");
        if (ut) {
          if (unlocked) ut.classList.add("active");
          else ut.classList.remove("active");
        }
      }
      if (s.MaxFrameLatency !== undefined) {
        var el = document.getElementById("settingsMaxLatency");
        if (el) el.value = s.MaxFrameLatency;
      }
      if (s.SerializeRender !== undefined) {
        var twoCores = String(s.SerializeRender) === "0";
        setSetting("twoCores", twoCores);
        document
          .getElementById("settingsTwoCores")
          .classList.toggle("active", twoCores);
      }
      if (s.VideoMemory !== undefined) {
        var fv =
          (s.VideoMemory === "1" || s.VideoMemory === 1) &&
          (s.StreamMinResident === "0" || s.StreamMinResident === 0);
        setSetting("fullVram", fv);
        var ft = document.getElementById("settingsFullVram");
        if (ft) {
          if (fv) ft.classList.add("active");
          else ft.classList.remove("active");
        }
      }

      if (s.networkpassword !== undefined && networkPwInput)
        networkPwInput.value = s.networkpassword;
      if (s.netpassword !== undefined) showNetPassword(s.netpassword);
      if (s.reduceStutter !== undefined) {
        setSetting(
          "reduceStutter",
          s.reduceStutter === true || s.reduceStutter === "1"
        );
        var rst = document.getElementById("settingsReduceStutter");
        if (rst) {
          if (s.reduceStutter === true || s.reduceStutter === "1")
            rst.classList.add("active");
          else rst.classList.remove("active");
        }
      }
      if (s.skipIntro !== undefined) {
        setSetting("skipIntro", s.skipIntro === true || s.skipIntro === "1");
        var sit = document.getElementById("settingsSkipIntro");
        if (sit) {
          if (s.skipIntro === true || s.skipIntro === "1")
            sit.classList.add("active");
          else sit.classList.remove("active");
        }
      }
      if (s.skipAllIntros !== undefined) {
        setSetting(
          "skipAllIntros",
          s.skipAllIntros === true || s.skipAllIntros === "1"
        );
        var sat = document.getElementById("settingsSkipAllIntros");
        if (sat) {
          if (s.skipAllIntros === true || s.skipAllIntros === "1")
            sat.classList.add("active");
          else sat.classList.remove("active");
        }
      }

      // On unless one of the two says otherwise, just like in the game.
      var limits =
        !/^(0|false)$/.test(String(s.assetLimits)) &&
        !/^(1|true)$/.test(String(s.disable_asset_pools));
      setSetting("assetLimits", limits);
      document
        .getElementById("settingsAssetLimits")
        .classList.toggle("active", limits);
      showPoolState();

      for (var poolKey in ASSET_POOL_DEFAULTS) {
        if (s[poolKey] !== undefined) {
          var poolInputs = document.querySelectorAll(
            '.asset-pool-input[data-pool="' + poolKey + '"]'
          );
          for (var pii = 0; pii < poolInputs.length; pii++) {
            poolInputs[pii].value = s[poolKey];
          }
        }
      }

      if (hostDownloadsSelect && s.hostDownloads !== undefined) {
        hostDownloadsSelect.value = s.hostDownloads;
        // Not one of the choices, which the game treats as asking.
        if (hostDownloadsSelect.selectedIndex < 0)
          hostDownloadsSelect.value = "ask";
      }
      if (s.workshop_retry_attempts !== undefined) {
        var wri = document.getElementById("settingsWorkshopRetry");
        if (wri) wri.value = s.workshop_retry_attempts;
      }
      if (s.workshop_timeout !== undefined) {
        var wti = document.getElementById("settingsWorkshopTimeout");
        if (wti) wti.value = s.workshop_timeout;
      }
    } catch (e) {}
  }

  loadGameSettings();

  var resetBtn = document.getElementById("settingsResetBtn");
  if (resetBtn) {
    resetBtn.onclick = function () {
      showConfirm(
        "Reset Settings",
        "Every setting goes back to its default, and the party password is cleared. This cannot be undone.",
        function () {
          try {
            var ex = getExternal();
            // Revert file-backed toggles
            if (ex) {
              if (ex.toggleReduceStutter) ex.toggleReduceStutter("0");
              if (ex.toggleSkipIntro) ex.toggleSkipIntro("0");
              if (ex.toggleSkipAllIntros) ex.toggleSkipAllIntros("0");
              if (ex.setGameSetting) {
                ex.setGameSetting("asset_limits_enabled", "1");
                ex.setGameSetting("disable_asset_pools", "0");
                ex.setGameSetting("networkpassword", "");
                ex.setGameSetting("netpassword", "");
                ex.setGameSetting("hostDownloads", "ask");
                ex.setGameSetting("workshop_retry_attempts", "30");
                ex.setGameSetting("workshop_timeout", "300");
                // Reset all pool sizes to defaults
                for (var pk in ASSET_POOL_DEFAULTS) {
                  ex.setGameSetting(pk, String(ASSET_POOL_DEFAULTS[pk]));
                }
              }
            }
          } catch (e) {}
          try {
            localStorage.removeItem("trapshack_settings");
          } catch (e) {}
          for (var k in SETTINGS_DEFAULTS) {
            setSetting(k, SETTINGS_DEFAULTS[k]);
          }
          applySettingsToUI();
          window.T7.resetLook();
          if (networkPwInput) networkPwInput.value = "";
          showNetPassword("");
          loadGameSettings();
          window.T7.toast("Settings reset", "Everything is back to normal from the next start of the game.");
        }
      );
    };
  }

  var assetPoolsResetBtn = document.getElementById("assetPoolsResetBtn");
  if (assetPoolsResetBtn) {
    assetPoolsResetBtn.onclick = function () {
      showConfirm(
        "Reset Asset Pools",
        "Reset all asset pool sizes to their default values?",
        function () {
          try {
            var ex = getExternal();
            var inputs = document.querySelectorAll(".asset-pool-input");
            for (var ri = 0; ri < inputs.length; ri++) {
              var poolKey = inputs[ri].getAttribute("data-pool");
              var defVal = ASSET_POOL_DEFAULTS[poolKey];
              if (defVal !== undefined) {
                inputs[ri].value = defVal;
                if (ex && ex.setGameSetting)
                  ex.setGameSetting(poolKey, String(defVal));
              }
            }
          } catch (e) {}
          window.T7.toast("Limits reset", "Every limit is back to normal from the next start of the game.");
        }
      );
    };
  }

  var workshopProgressFolder = document.getElementById(
    "workshopProgressFolder"
  );
  if (workshopProgressFolder) {
    workshopProgressFolder.onclick = function () {
      if (_workshopDownloadFolder && _workshopDownloadFolder.length > 0) {
        try {
          getExternal().openFolder(_workshopDownloadFolder);
        } catch (e) {}
      }
    };
  }

  refreshModsGrid();

  var creditsPopup = document.getElementById("creditsPopup");
  var versionDisplay = document.getElementById("creditsBtn");
  if (versionDisplay && creditsPopup) {
    versionDisplay.onclick = function () {
      creditsPopup.classList.add("active");
    };
    var creditsClose = creditsPopup.querySelector(".popup-close");
    if (creditsClose) {
      creditsClose.onclick = function () {
        creditsPopup.classList.remove("active");
      };
    }
    creditsPopup.onclick = function (e) {
      if (e.target === creditsPopup) {
        creditsPopup.classList.remove("active");
      }
    };
  }

  // Popups: Escape closes the top one, Tab stays inside it, and the focus goes
  // back to where it was.
  var popups = document.querySelectorAll(".popup-backdrop, .workshop-modal");
  // These two handle Escape themselves.
  var ownPopups = ["addFriendPopup", "updatePopup"];
  var lastPopup = null;
  var focusBefore = null;

  function topPopup() {
    for (var i = popups.length - 1; i >= 0; i--)
      if (popups[i].classList.contains("active")) return popups[i];
    return null;
  }

  function focusable(popup) {
    return Array.prototype.filter.call(
      popup.querySelectorAll("button, a[href], input, select, textarea"),
      function (node) {
        return !node.disabled && node.offsetParent !== null;
      }
    );
  }

  function followPopup() {
    var popup = topPopup();
    if (popup === lastPopup) return;
    if (!lastPopup) focusBefore = document.activeElement;
    lastPopup = popup;
    if (!popup) {
      if (focusBefore && focusBefore.isConnected) focusBefore.focus();
      focusBefore = null;
    } else focusInside(popup, 5);
  }

  // A popup that is still fading in cannot take the focus yet.
  function focusInside(popup, tries) {
    if (popup !== topPopup() || popup.contains(document.activeElement)) return;
    var nodes = focusable(popup);
    var main = nodes.filter(function (node) {
      return node.classList.contains("btn");
    })[0];
    if (main || nodes[0]) (main || nodes[0]).focus();
    if (tries && !popup.contains(document.activeElement))
      setTimeout(function () {
        focusInside(popup, tries - 1);
      }, 50);
  }

  var popupWatch = new MutationObserver(followPopup);
  for (var wi = 0; wi < popups.length; wi++)
    popupWatch.observe(popups[wi], {
      attributes: true,
      attributeFilter: ["class"],
    });

  document.addEventListener("keydown", function (e) {
    var popup = topPopup();
    if (!popup) return;
    if (e.key === "Escape" && ownPopups.indexOf(popup.id) < 0) {
      popup.querySelector(".popup-close, .workshop-modal-close").click();
    } else if (e.key === "Tab") {
      var nodes = focusable(popup);
      var at = nodes.indexOf(document.activeElement);
      var end = e.shiftKey ? 0 : nodes.length - 1;
      if (nodes.length && (at < 0 || at === end)) {
        e.preventDefault();
        nodes[e.shiftKey ? nodes.length - 1 : 0].focus();
      }
    }
  });
})();
