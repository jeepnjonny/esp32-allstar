/**
 * Cross-module actions, registered once in main.js.
 * This keeps modules such as api.js from importing pages, which would make
 * an import cycle.
 */
const handlers = {
  render: () => {},
  showLogin: () => {},
  showSetup: () => {},
  logOut: () => {},
  confirmLeave: () => true,
};

export function registerHandlers(partial) {
  Object.assign(handlers, partial);
}

export const renderApp = () => handlers.render();
export const showLoginPage = () => handlers.showLogin();
export const showSetupPage = () => handlers.showSetup();
export const logOut = () => handlers.logOut();
export const confirmLeave = () => handlers.confirmLeave();
