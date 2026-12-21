/* The phone page: GET / shows the buttons, POST /do?a=<action>&i=<number> runs one.
   Home network only, no PIN (the user's choice). Needs sandbox_logic.h before it. */

static size_t web_page(char *out, size_t cap) {
    size_t n = 0;
#define ADD(...) do { if (n < cap) n += (size_t)snprintf(out + n, cap - n, __VA_ARGS__); } while (0)
#define ADD_LABEL(s) do { for (const char *p = (s); *p; p++) if (*p == '\'') ADD("&#39;"); else ADD("%c", *p); } while (0)
#define OPEN(id, title, open) ADD("<details id=%s%s><summary>%s</summary>", id, (open) ? " open" : "", title)
#define SHUT ADD("</details>")
#define GRID ADD("<div class=g>")
#define ENDGRID ADD("</div>")
#define BUTTONS(list, action) for (int i = 0; i < (int)(sizeof list / sizeof list[0]); i++) { \
        ADD("<button onclick=\"go('" action "',%d)\">", list[i]); ADD_LABEL(PEDS[list[i]].name); ADD("</button>"); }
    ADD("<!doctype html><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\">"
        "<title>Miami-Menu</title><style>"
        "body{font:16px system-ui,sans-serif;background:#141017;color:#f3eef7;margin:0;padding:16px;max-width:480px}"
        "h1{font-size:26px;letter-spacing:.08em;text-align:center;margin:0 0 10px}"
        "details{border-top:1px solid #2b2333}details details{border:0;margin-left:10px}"
        "summary{font-size:13px;text-transform:uppercase;letter-spacing:.06em;color:#b7a9c4;padding:14px 0;cursor:pointer}"
        "details[open]>summary{color:#f3eef7}details[open]{padding-bottom:10px}"
        ".g{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:8px}"
        "button{font:inherit;padding:14px 8px;border:0;border-radius:10px;background:#2b2333;color:inherit}"
        "button:active{background:#c2448f}button.on{background:#c2448f}"
        "input{font:inherit;padding:14px 8px;border:1px solid #4a3d57;border-radius:10px;background:#1d1822;color:inherit;min-width:0}"
        "#s{position:sticky;top:0;background:#141017;padding:8px 0;min-height:22px;color:#ff9fd0}</style>"
        "<h1>MIAMI-MENU</h1><div id=s>ready</div>");
    OPEN("you", "You", 1); GRID;
    ADD("<button id=god class=\"%s\" onclick=\"go('god',0,this)\">God mode</button>"
        "<button id=wanted class=\"%s\" onclick=\"go('wanted',0,this)\">Never wanted</button>"
        "<button class=\"%s\" onclick=\"go('sjump',0,this)\">Super jump (&#9633;, no damage)</button>"
        "<button class=\"%s\" onclick=\"go('punch',0,this)\">Super punch cars (&#9675;)</button>"
        "<button class=\"%s\" onclick=\"go('srun',0,this)\">Super run (hold &#10005;)</button>"
        "<button onclick=\"go('skydive')\">Skydive</button><button class=\"%s\" onclick=\"go('sfly',0,this)\">Superman fly (hold L3)</button>",
        god_on ? "on" : "", nowanted_on ? "on" : "", sjump_on ? "on" : "", punch_on ? "on" : "", srun_on ? "on" : "", sfly_on ? "on" : "");
    ENDGRID; SHUT;

#ifdef HAVE_PEDS
    OPEN("model", "Player model", 0);
    ADD("<div class=g><button class=on onclick=\"go('restore')\">Restore original player</button></div>");
    OPEN("pm1", "People", 0); GRID; BUTTONS(PED_PEOPLE, "model"); ENDGRID; SHUT;
    OPEN("pm2", "Story characters", 0); GRID; BUTTONS(PED_STORY, "model"); ENDGRID; SHUT;
    OPEN("pm3", "Animals (some are refused)", 0); GRID; BUTTONS(PED_ANIMALS, "model"); ENDGRID; SHUT;
    OPEN("pm4", "Any model", 0);
    ADD("<div class=g><input id=q placeholder=\"name or hex hash\" maxlength=40>"
        "<button onclick=\"go('find',0,null,document.getElementById('q').value)\">Apply</button></div>");
    SHUT; SHUT;
#endif

    OPEN("tp", "Teleport and places", 0); GRID;
    ADD("<button onclick=\"go('teleport')\">To waypoint</button><button onclick=\"go('save')\">Save this place</button>"
        "<button onclick=\"go('back')\">Back to saved place</button>");
    for (int i = 0; i < (int)NPLACES; i++) {
        ADD("<button onclick=\"go('place',%d)\">", i);
        ADD_LABEL(PLACES[i].name);
        ADD("</button>");
    }
    ENDGRID; SHUT;

    OPEN("guns", "Weapons", 0); GRID;
    for (int i = 0; i < (int)NWEAPONS; i++) {
        ADD("<button onclick=\"go('gun',%d)\">", i);
        ADD_LABEL(WEAPONS[i].name);
        ADD("</button>");
    }
    ENDGRID; SHUT;

    OPEN("car", "Your car", 0); GRID;
    ADD("<button onclick=\"go('fix')\">Fix</button><button onclick=\"go('boost')\">Boost</button>"
        "<button onclick=\"go('jump')\">Jump (you or car)</button>"
        "<button class=\"%s\" onclick=\"go('fly',0,this)\">Flying car (hold L3)</button>", fly_on ? "on" : "");
    ENDGRID; SHUT;

    OPEN("around", "Cars around you", 0); GRID;
    ADD("<button onclick=\"go('push')\">Push away</button><button onclick=\"go('pull')\">Pull in</button>"
        "<button class=\"%s\" onclick=\"go('freeze',0,this)\">Freeze</button>", freeze_on ? "on" : "");
    ENDGRID; SHUT;

    OPEN("chaos", "Chaos", 0); GRID;
    ADD("<button onclick=\"go('explode')\">Explode cars</button><button onclick=\"go('npcsky')\">NPC skydive</button>"
        "<button class=\"%s\" onclick=\"go('tornado',0,this)\">Car tornado</button>"
        "<button class=\"%s\" onclick=\"go('shield',0,this)\">Force field</button>", tornado_on ? "on" : "", shield_on ? "on" : "");
    ENDGRID; SHUT;

    OPEN("spawn", "Spawn cars", 0); GRID;
    ADD("<button onclick=\"go('despawn')\">Despawn spawned cars</button>");
    for (int i = 0; i < (int)NCARS; i++) {
        ADD("<button onclick=\"go('spawn',%d)\">", i);
        ADD_LABEL(CARS[i].name);
        ADD("</button>");
    }
    ENDGRID; SHUT;
    ADD("<script>let busy=0;async function go(a,i,b,q){if(busy)return;busy=1;const s=document.getElementById('s');"
        "s.textContent='...';try{const r=await fetch('/do?a='+a+'&i='+(i||0)+(q?'&q='+encodeURIComponent(q):''),{method:'POST'});s.textContent=await r.text();"
        "if(b)b.classList.toggle('on',s.textContent.endsWith(' on'));if(a=='skydive'&&s.textContent.endsWith(' on'))document.getElementById('god').classList.add('on')}catch(e){s.textContent='no answer: is the game still open?'}busy=0}"
        "document.querySelectorAll('details').forEach(d=>{const k='open-'+d.id;if(localStorage[k])d.open=localStorage[k]=='1';"
        "d.addEventListener('toggle',()=>{localStorage[k]=d.open?'1':'0'})})</script>");
#undef ADD
#undef ADD_LABEL
#undef OPEN
#undef SHUT
#undef GRID
#undef ENDGRID
#undef BUTTONS
    return n < cap ? n : cap - 1;
}

/* request = the first bytes received; fills out with a whole HTTP response and returns its length */
static size_t web_handle(const char *request, char *out, size_t cap) {
    static char body[12288];
    const char *type = "text/html", *status = "200 OK";
    size_t len = 0;
    char name[16] = "";
    int arg = -1;
    if (!strncmp(request, "GET / ", 6)) len = web_page(body, sizeof body);
    else if (sscanf(request, "POST /do?a=%15[a-z]&i=%d ", name, &arg) == 2) {
        type = "text/plain";
#ifdef HAVE_PEDS
        const char *q = strstr(request, "&q=");             /* typed text, %-encoded */
        size_t k = 0;
        for (q = q ? q + 3 : ""; *q && *q != ' ' && *q != '&' && k + 1 < sizeof model_query; q++) {
            unsigned v = 0;
            if (*q == '%' && sscanf(q + 1, "%2x", &v) == 1 && q[1] && q[2]) { q += 2; model_query[k++] = v >= 32 && v < 127 ? (char)v : '?'; }
            else model_query[k++] = *q == '+' ? ' ' : *q;
        }
        model_query[k] = 0;
#endif
        len = (size_t)snprintf(body, sizeof body, "%s", do_action(name, arg));
        step(body);                                       /* the log keeps what the phone was told */
    } else {
        type = "text/plain"; status = "404 Not Found";
        len = (size_t)snprintf(body, sizeof body, "not found");
    }
    int head = snprintf(out, cap, "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\n"
                        "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, type, len);
    if (head < 0 || (size_t)head + len >= cap) return 0;
    memcpy(out + head, body, len);
    return (size_t)head + len;
}
