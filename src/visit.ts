// One request per page load, to api/visit.ts. It carries nothing: the server works out a rough place from the connection.
if (import.meta.env.PROD && !navigator.webdriver && !/^(localhost|127\.|\[::1\])/.test(location.hostname)) void fetch('/api/visit', { method: 'POST', keepalive: true, credentials: 'omit' }).catch(() => { /* offline or blocked: nothing depends on it */ });
