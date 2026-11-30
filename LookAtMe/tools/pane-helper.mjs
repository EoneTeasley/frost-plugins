// Tiny local helper for the browser pane: /recv?name=X#<dataURL> saves the picture to concept/ai/X.
import http from 'node:http'; import fs from 'node:fs';
const OUT = '~/RiderProjects/LookAtMe/concept/ai/';
http.createServer((q, r) => {
  const u = new URL(q.url, 'http://x');
  if (u.pathname === '/recv') {
    r.writeHead(200, { 'content-type': 'text/html' });
    r.end(`<script>const d=location.hash.slice(1);fetch('/save?name='+encodeURIComponent(new URLSearchParams(location.search).get('name')),{method:'POST',body:d}).then(x=>x.text()).then(t=>document.body.textContent='saved '+t)</script>`);
  } else if (u.pathname === '/save') {
    let b = ''; q.on('data', c => b += c); q.on('end', () => {
      const name = (u.searchParams.get('name') || 'pic').replace(/[^a-z0-9_-]/gi, '');
      const m = b.match(/^data:image\/(\w+);base64,(.*)$/s);
      if (!m) { r.end('bad'); return; }
      const f = OUT + name + '.' + (m[1] === 'jpeg' ? 'jpg' : m[1]); fs.writeFileSync(f, Buffer.from(m[2], 'base64'));
      r.end(f + ' ' + fs.statSync(f).size);
    });
  } else { r.writeHead(404); r.end(); }
}).listen(8799, '127.0.0.1', () => console.log('helper on 8799'));
