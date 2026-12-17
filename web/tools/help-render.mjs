/**
 * Markdown to HTML for the on-node help page: only what docs/user-guide.md uses
 * (headings, paragraphs, nested lists, tables, fenced code, quotes, bold, italic,
 * code spans, links). Images and local file links are dropped: the node serves one page.
 */
const esc = s => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");

export const slug = text => text.toLowerCase().replace(/[^a-z0-9 _-]/g, "").trim().replace(/ /g, "-");

function inline(text) {
  const keep = [];
  const hold = html => `\u0000${keep.push(html) - 1}\u0000`;
  let s = text
    .replace(/<a id="([\w-]+)"><\/a>/g, (_, id) => hold(`<a id="${id}"></a>`))
    .replace(/<img[^>]*>/g, "")
    .replace(/!\[([^\]]*)\]\([^)]*\)/g, (_, alt) => hold(`<em>[figure: ${esc(alt)}]</em>`))
    .replace(/`([^`]+)`/g, (_, code) => hold(`<code>${esc(code)}</code>`))
    .replace(/\\([\\*_[\]()#+.!|-])/g, (_, ch) => hold(ch));      // a backslash escape: *05 is a DTMF code, not emphasis
  s = esc(s)
    .replace(/\[([^\]]+)\]\(([^)]+)\)/g, (_, label, url) =>
      /^(#|https?:)/.test(url) ? `<a href="${url}">${label}</a>` : label)
    .replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>")
    .replace(/(^|[^\w*])\*([^*\s][^*]*)\*(?![\w*])/g, "$1<em>$2</em>");
  return s.replace(/\u0000(\d+)\u0000/g, (_, i) => keep[i]);
}

const cells = row => row.trim().replace(/^\||\|$/g, "").split(/(?<!\\)\|/).map(c => inline(c.trim().replace(/\\\|/g, "|")));

export function render(md) {
  const lines = md.replace(/\r\n/g, "\n").split("\n");
  const out = [];
  const stack = [];                               // open lists: { indent, tag }
  const closeLists = to => { while (stack.length > to) out.push(`</li></${stack.pop().tag}>`); };
  let para = [];
  const flush = () => { if (para.length) out.push(`<p>${inline(para.join(" "))}</p>`); para = []; };

  for (let i = 0; i < lines.length; i++) {
    const line = lines[i];
    let m;
    if ((m = line.match(/^```/))) {
      flush(); closeLists(0);
      const code = [];
      for (i++; i < lines.length && !lines[i].startsWith("```"); i++) code.push(lines[i]);
      out.push(`<pre><code>${esc(code.join("\n"))}</code></pre>`);
    } else if ((m = line.match(/^(#{1,4}) +(.*)$/))) {
      flush(); closeLists(0);
      const text = m[2].replace(/<[^>]*>/g, "");
      out.push(`<h${m[1].length} id="${slug(text)}">${inline(m[2])}</h${m[1].length}>`);
    } else if (/^\|/.test(line)) {
      flush(); closeLists(0);
      const rows = [];
      for (; i < lines.length && /^\|/.test(lines[i]); i++) rows.push(lines[i]);
      i--;
      const body = rows.filter((r, k) => !(k === 1 && /^[|\s:-]+$/.test(r)));
      out.push("<table><thead><tr>" + cells(body[0]).map(c => `<th>${c}</th>`).join("") + "</tr></thead><tbody>" +
        body.slice(1).map(r => "<tr>" + cells(r).map(c => `<td>${c}</td>`).join("") + "</tr>").join("") +
        "</tbody></table>");
    } else if ((m = line.match(/^> ?(.*)$/))) {
      flush(); closeLists(0);
      const q = [m[1]];
      for (; i + 1 < lines.length && /^> ?/.test(lines[i + 1]); i++) q.push(lines[i + 1].replace(/^> ?/, ""));
      out.push(`<blockquote>${inline(q.join(" "))}</blockquote>`);
    } else if ((m = line.match(/^( *)([-*]|\d+\.) +(.*)$/))) {
      flush();
      const indent = m[1].length, tag = /\d/.test(m[2]) ? "ol" : "ul";
      while (stack.length && stack[stack.length - 1].indent > indent) out.push(`</li></${stack.pop().tag}>`);
      let top = stack[stack.length - 1];
      if (top && top.indent === indent && top.tag !== tag) { out.push(`</li></${stack.pop().tag}>`); top = null; }
      if (top && top.indent === indent) out.push("</li>");
      else { stack.push({ indent, tag }); out.push(`<${tag}>`); }
      out.push(`<li>${inline(m[3])}`);
    } else if (/^\s*$/.test(line)) {
      flush();
      if (stack.length && !/^ +\S|^( *)([-*]|\d+\.) /.test(lines[i + 1] || "")) closeLists(0);
    } else if (stack.length && /^ +\S/.test(line)) {
      out.push(" " + inline(line.trim()));      // a wrapped line of the list item above
    } else {
      closeLists(0);
      para.push(line.trim());
    }
  }
  flush(); closeLists(0);
  return out.join("\n");
}

export const CSS = `
body{margin:0;background:var(--bg);color:var(--text);font:16px/1.55 system-ui,sans-serif}
header{position:sticky;top:0;background:var(--panel);border-bottom:1px solid var(--line);padding:.6rem 1rem;display:flex;gap:1rem;align-items:center}
header a{color:var(--acc);text-decoration:none}
main{max-width:50rem;margin:0 auto;padding:1rem}
h1,h2,h3,h4{line-height:1.25;margin:1.6em 0 .5em}h1{margin-top:.5em}
a{color:var(--acc)}code{background:var(--panel);padding:.1em .3em;border-radius:3px;font-size:.9em}
pre{background:var(--panel);padding:.8rem;border-radius:6px;overflow-x:auto}pre code{padding:0;background:none}
table{border-collapse:collapse;display:block;overflow-x:auto}th,td{border:1px solid var(--line);padding:.3rem .6rem;text-align:left;vertical-align:top}
th{background:var(--panel)}blockquote{margin:1em 0;padding:.1rem 1rem;border-left:4px solid var(--warn);background:var(--panel)}
em{color:var(--dim)}strong em,em strong{color:inherit}`;
