# Serves a page whose fields post their text back. The last one is like a selected cell
# of Google Sheets: it takes text only after a key press, until Escape.
import http.server,threading,urllib.parse
state={'v':None}
HTML=b'''<!doctype html><meta charset=utf-8><title>t</title><textarea id=a autofocus style="width:90vw;height:40vh"></textarea><input id=i><div id=e contenteditable style="height:50px;border:1px solid"></div><input id=p type=password><div id=c contenteditable style="height:30px;border:1px solid"></div>
<script>let q=0;const s=t=>navigator.sendBeacon('/v',(++q)+'|'+t);for(const x of document.querySelectorAll('textarea,input'))x.oninput=()=>s(x.value);e.oninput=()=>s(e.innerText);
let edits=false;c.onkeydown=k=>{if(k.key=='Escape'){edits=false;c.innerText='';s('')}else if(k.key.length==1&&!k.ctrlKey)edits=true};c.oninput=()=>{if(!edits)c.innerText='';s(c.innerText)};onload=()=>{a.focus();s('')}
onkeydown=k=>{if(k.key=='F2'){k.preventDefault();document.querySelector('#'+({a:'i',i:'e',e:'p',p:'c',c:'a'})[document.activeElement.id]).focus()}}</script>'''
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s): s.send_response(200); s.send_header('content-type','text/html'); s.end_headers(); s.wfile.write(HTML)
    def do_POST(s):
        n,_,t=s.rfile.read(int(s.headers.get('content-length',0))).decode(errors='replace').partition('|')
        n=int(n) if n.isdigit() else 0  # Chrome's own requests land here too
        if n>state.get('n',0): state['n']=n; state['v']=t
        s.send_response(204); s.end_headers()
    def log_message(s,*a): pass
srv=http.server.ThreadingHTTPServer(('127.0.0.1',0),H); threading.Thread(target=srv.serve_forever,daemon=True).start()
URL=f'http://127.0.0.1:{srv.server_port}/'
