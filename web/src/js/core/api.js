import { state } from "./state.js";
import { showLoginPage } from "./commands.js";

function handleUnauthorized(response, path) {
  if (response.status === 401 && path !== "/api/login" && state.session?.authed) {
    state.session.authed = false;
    showLoginPage();
  }
}

function apiError(response, data) {
  const error = new Error(data?.error || response.statusText);
  error.status = response.status;
  error.data = data;
  return error;
}

/**
 * Call the node's JSON API.
 *
 * body === undefined makes a GET. Any other body makes a JSON POST, unless
 * raw is true, in which case the body is sent as-is (file uploads).
 * A 401 on a logged-in page means the session ended: go to the login page.
 */
export async function api(path, body, raw = false) {
  const options = body === undefined ? {} : {
    method: "POST",
    headers: raw ? {} : { "Content-Type": "application/json" },
    body: raw ? body : JSON.stringify(body),
  };

  const response = await fetch(path, options);

  let data = null;
  try {
    data = await response.json();
  } catch {
    // Empty or non-JSON reply; the status code still tells the story.
  }

  handleUnauthorized(response, path);

  if (!response.ok) throw apiError(response, data);
  return data;
}

/** Read a plain text API reply, with the same login and error handling. */
export async function apiText(path) {
  const response = await fetch(path, { cache: "no-store" });
  if (!response.ok) {
    let data = null;
    try {
      data = await response.json();
    } catch {
      // Not JSON; keep the status text.
    }
    handleUnauthorized(response, path);
    throw apiError(response, data);
  }
  return response.text();
}
