import { $, h } from "./core/dom.js";
import { registerHandlers } from "./core/commands.js";
import { registerPage, render } from "./core/router.js";
import { boot } from "./features/session.js";
import { confirmLeave, installUnloadGuard } from "./pages/settings/dirty.js";
import { pageDashboard } from "./pages/dashboard/index.js";
import { pageSettings } from "./pages/settings/index.js";
import { pageSystem } from "./pages/system.js";
import { pageRadioSetup, leaveRadioSetup } from "./pages/radio-setup.js";

// Wire the cross-module actions once, then let each module stay independent.
registerHandlers({ render, confirmLeave });

registerPage("dashboard", pageDashboard);
registerPage("radio", pageRadioSetup, leaveRadioSetup);
registerPage("settings", pageSettings);
registerPage("system", pageSystem);

installUnloadGuard();

boot().catch(error => {
  const app = $("#app");
  app.replaceChildren(h("p", { class: "err" }, "Could not reach the node: " + error.message));
});
