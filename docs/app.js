(() => {
  // 1. Selector de esquema de color claro/oscuro de dos estados (respeta preferencia del sistema)
  const metaScheme = document.querySelector('meta[name="color-scheme"]');
  const themeBtn = document.getElementById("theme-toggle");
  const systemDark = window.matchMedia("(prefers-color-scheme: dark)");

  const getStoredScheme = () => {
    try {
      const val = localStorage.getItem("color-scheme");
      return val === "light" || val === "dark" ? val : null;
    } catch {
      return null;
    }
  };

  const applyScheme = (stored) => {
    if (metaScheme) {
      metaScheme.content = stored ?? "light dark";
    }
  };

  if (themeBtn && metaScheme) {
    themeBtn.addEventListener("click", () => {
      const stored = getStoredScheme();
      const currentRendered = stored ?? (systemDark.matches ? "dark" : "light");
      const target = currentRendered === "dark" ? "light" : "dark";
      const currentSystem = systemDark.matches ? "dark" : "light";

      try {
        if (target === currentSystem) {
          localStorage.removeItem("color-scheme");
          applyScheme(null);
        } else {
          localStorage.setItem("color-scheme", target);
          applyScheme(target);
        }
      } catch {
        applyScheme(target === currentSystem ? null : target);
      }
    });

    window.addEventListener("storage", (event) => {
      if (event.key === "color-scheme") {
        const val = event.newValue;
        applyScheme(val === "light" || val === "dark" ? val : null);
      }
    });
  }

  // 2. Pestañas accesibles de instalación (selección sigue al foco + soporte hidden="until-found")
  for (const tablist of document.querySelectorAll('[role="tablist"]')) {
    const tabs = Array.from(tablist.querySelectorAll('[role="tab"]'));
    const panels = tabs
      .map((tab) => document.querySelector(`[role="tabpanel"][aria-labelledby="${CSS.escape(tab.id)}"]`))
      .filter(Boolean);

    const selectTab = (selected, moveFocus = false) => {
      for (const tab of tabs) {
        const isCurrent = tab === selected;
        tab.setAttribute("aria-selected", String(isCurrent));
        tab.tabIndex = isCurrent ? 0 : -1;
        tab.toggleAttribute("focusgroupstart", isCurrent);
      }

      for (const panel of panels) {
        const isCurrent = panel.getAttribute("aria-labelledby") === selected.id;
        if (isCurrent) {
          panel.hidden = false;
        } else {
          panel.hidden = "until-found";
        }
      }

      selected.scrollIntoView({ block: "nearest", inline: "nearest" });
      if (moveFocus) {
        selected.focus();
      }
    };

    for (const tab of tabs) {
      tab.addEventListener("click", () => selectTab(tab, false));
    }

    tablist.addEventListener("keydown", (event) => {
      const currentIndex = tabs.indexOf(document.activeElement);
      if (currentIndex === -1) return;

      let nextIndex = -1;
      if (event.key === "ArrowRight") {
        nextIndex = (currentIndex + 1) % tabs.length;
      } else if (event.key === "ArrowLeft") {
        nextIndex = (currentIndex - 1 + tabs.length) % tabs.length;
      } else if (event.key === "Home") {
        nextIndex = 0;
      } else if (event.key === "End") {
        nextIndex = tabs.length - 1;
      }

      if (nextIndex !== -1) {
        event.preventDefault();
        selectTab(tabs[nextIndex], true);
      }
    });

    for (const panel of panels) {
      panel.addEventListener("beforematch", () => {
        const ownerTab = tabs.find((t) => t.id === panel.getAttribute("aria-labelledby"));
        if (ownerTab) {
          selectTab(ownerTab, false);
        }
      });
    }
  }

  // 3. Botones de copiado al portapapeles con región viva accesible (ES / EN)
  const isEnglish = (document.documentElement.lang || "").toLowerCase().startsWith("en");
  const copiedLabel = isEnglish ? "Copied" : "Copiado";
  const copiedAnnounce = isEnglish
    ? "Commands copied to clipboard."
    : "Comandos copiados al portapapeles.";
  const copyErrorAnnounce = isEnglish
    ? "Could not copy automatically; select the block using the keyboard."
    : "No se pudo copiar automáticamente; selecciona el bloque con el teclado.";

  const liveStatus = document.getElementById("live-status");
  let announceTimer = 0;

  for (const btn of document.querySelectorAll(".copy-btn[data-copy-target]")) {
    btn.addEventListener("click", async () => {
      const targetId = btn.getAttribute("data-copy-target");
      const codeEl = targetId ? document.getElementById(targetId) : null;
      if (!codeEl || !navigator.clipboard) return;

      try {
        await navigator.clipboard.writeText(codeEl.textContent.trim());
        const labelSpan = btn.querySelector(".copy-label");
        const originalText = labelSpan ? labelSpan.textContent : (isEnglish ? "Copy" : "Copiar");
        btn.setAttribute("data-copied", "true");
        if (labelSpan) labelSpan.textContent = copiedLabel;

        window.clearTimeout(announceTimer);
        if (liveStatus) {
          liveStatus.textContent = "";
          announceTimer = window.setTimeout(() => {
            liveStatus.textContent = copiedAnnounce;
          }, 60);
        }

        window.setTimeout(() => {
          btn.removeAttribute("data-copied");
          if (labelSpan) labelSpan.textContent = originalText;
        }, 2000);
      } catch {
        if (liveStatus) {
          liveStatus.textContent = copyErrorAnnounce;
        }
      }
    });
  }
})();
