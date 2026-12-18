// The page TONE3000 sends the sign-in back to (opened as a popup by the Models page): it hands what TONE3000 put on its
// address to the page that opened it, on the same site only, and closes.
const back = { tone3000: location.search };
if (window.opener && window.opener !== window) { window.opener.postMessage(back, location.origin); window.close(); }
else document.getElementById('msg').textContent = 'You can close this tab and go back to Frost.';
