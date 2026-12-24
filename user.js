// Sweetfox (Firefox 162+ Nova)
// Native DirectComposition transparent swapchain + Sweetfox SWCA Acrylic DWM engine.
// Deliberately omits browser.uiCustomization.state and browser.toolbars.bookmarks.visibility
// so your existing toolbar layout and Customize Toolbar freedom remain 100% untouched.

// 1. Enable userChrome.css and userContent.css loading
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);

// 2. Disable Firefox's stock DWMSBT_TRANSIENTWINDOW (which injects Windows 11's milky
//    gray luminosity veil and inherits ColorPrevalence=1 accent titlebars).
//    Gecko still enables full DirectComposition transparent swapchain + DwmExtendFrameIntoClientArea(-1)
//    whenever :root has background-color: transparent, allowing sweetfox.exe to apply
//    crystal-clear, zero-haze SWCA Acrylic without fighting nsWindow::UpdateMicaBackdrop.
user_pref("widget.windows.mica", false);

// 3. Keep native Windows 11 Acrylic on context menus/popups independently
user_pref("widget.windows.mica.popups", 1);

// 4. Never paint Windows accent color (ColorPrevalence=1) onto tabs/titlebar
user_pref("browser.theme.windows.accent-color-in-tabs.enabled", false);

// 5. Allow browser content surface transparency (about:newtab, Google, WhatsApp Web, etc.)
user_pref("browser.tabs.allow_transparent_browser", true);

// 6. Keep private windows aligned with the blended glass aesthetic
user_pref("browser.theme.dark-private-windows", false);

// 7. Prevent opaque black/white flashes on blank tabs and tab transitions
user_pref("browser.display.background_color", "#00000000");
user_pref("browser.display.background_color.dark", "#00000000");

// 8. Enable CSS backdrop-filter for frosted glass popovers, URL dropdown, and cards
user_pref("layout.css.backdrop-filter.enabled", true);
