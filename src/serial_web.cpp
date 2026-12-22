#include "serial_web.h"
#include "secrets.h"
#include <WebServer.h>
#include <cstring>

static WebServer server(80);
static const size_t MAX_LINES = 80;
static const size_t MAX_LINE_LEN = 128;
// Buffer fixo: evita fragmentacao do heap causada por 80 objetos String
static char logLines[MAX_LINES][MAX_LINE_LEN];
static size_t logHead = 0;
static size_t logCount = 0;

static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>ESP32 Pseudo Serial</title>
  <style>
    body { background: #0b1220; color: #e2e8f0; font-family: monospace; margin: 0; padding: 16px; }
    h2 { margin: 0 0 12px; font-size: 16px; color: #38bdf8; }
    .auth { display: flex; gap: 8px; margin-bottom: 10px; }
    #term {
      background: #050811; border: 1px solid #1e293b; border-radius: 8px;
      padding: 12px; height: 62vh; overflow-y: auto; white-space: pre-wrap;
      font-size: 13px; line-height: 1.45;
    }
    .bar { display: flex; gap: 8px; margin-top: 10px; }
    input {
      flex: 1; background: #131c31; color: #fff; border: 1px solid #334155;
      border-radius: 6px; padding: 10px; font-family: monospace;
    }
    button {
      background: #10b981; color: #042f2e; border: none; border-radius: 6px;
      padding: 10px 16px; font-weight: bold; cursor: pointer;
    }
  </style>
</head>
<body>
  <h2>ESP32 Pseudo Serial (Rede Local)</h2>
  <div class="auth">
    <input id="token" type="password" placeholder="Token de autenticacao (X-Auth-Token)" />
  </div>
  <div id="term">Conectando ao ESP32...</div>
  <div class="bar">
    <input id="cmd" type="text" placeholder="Digite um comando (ex: status, help) e pressione Enter" />
    <button onclick="sendCmd()">Enviar</button>
  </div>
  <script>
    const term = document.getElementById("term");
    const cmdInput = document.getElementById("cmd");
    const tokenInput = document.getElementById("token");

    async function pullLogs() {
      try {
        const res = await fetch("/logs", {
          cache: "no-store",
          headers: { "X-Auth-Token": tokenInput.value.trim() }
        });
        if (res.status === 401) { term.textContent = "Informe o token para ver os logs."; return; }
        if (!res.ok) return;
        const text = await res.text();
        const atBottom = term.scrollTop + term.clientHeight >= term.scrollHeight - 20;
        term.textContent = text;
        if (atBottom) term.scrollTop = term.scrollHeight;
      } catch (_) {}
    }

    async function sendCmd() {
      const val = cmdInput.value.trim();
      const tok = tokenInput.value.trim();
      if (!val) return;
      cmdInput.value = "";
      const res = await fetch("/cmd", {
        method: "POST",
        headers: {
          "Content-Type": "text/plain",
          "X-Auth-Token": tok
        },
        body: val
      });
      if (!res.ok) {
        const errText = await res.text();
        alert("Falha (" + res.status + "): " + errText);
      }
      setTimeout(pullLogs, 150);
    }

    cmdInput.addEventListener("keydown", (e) => {
      if (e.key === "Enter") sendCmd();
    });

    pullLogs();
    setInterval(pullLogs, 1000);
  </script>
</body>
</html>
)rawliteral";

static bool tokenValido(const String& recebido) {
  const char* esperado = WEB_CMD_TOKEN;
  const size_t lenEsperado = strlen(esperado);
  if (lenEsperado == 0 || recebido.length() != lenEsperado) return false;
  return memcmp(recebido.c_str(), esperado, lenEsperado) == 0;
}

static bool estaAutenticado() {
  String token;
  if (server.hasHeader("X-Auth-Token")) {
    token = server.header("X-Auth-Token");
  } else if (server.hasHeader("Authorization")) {
    String auth = server.header("Authorization");
    if (auth.startsWith("Bearer ")) {
      token = auth.substring(7);
    }
  }
  token.trim();
  return tokenValido(token);
}

static bool ehComandoValidoRapido(const String& cmd) {
  if (cmd.length() == 0 || cmd.length() > 128) return false;

  for (size_t i = 0; i < cmd.length(); i++) {
    uint8_t c = static_cast<uint8_t>(cmd[i]);
    if (c < 32 || c > 126) return false;
  }

  if (cmd == "help" || cmd == "status") return true;
  if (cmd.startsWith("{") && cmd.endsWith("}")) return true;
  return false;
}

void webLog(const char* msg) {
  Serial.println(msg);
  strlcpy(logLines[logHead], msg, MAX_LINE_LEN);
  logHead = (logHead + 1) % MAX_LINES;
  if (logCount < MAX_LINES) logCount++;
}

void webLogf(const char* fmt, ...) {
  char buf[MAX_LINE_LEN];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  webLog(buf);
}

static String buildLogsText() {
  String out;
  out.reserve(logCount * 64);
  size_t start = (logCount == MAX_LINES) ? logHead : 0;
  for (size_t i = 0; i < logCount; i++) {
    size_t idx = (start + i) % MAX_LINES;
    out += logLines[idx];
    out += '\n';
  }
  return out;
}

static void handleCmd() {
  if (!estaAutenticado()) {
    server.send(401, "text/plain", "Unauthorized");
    return;
  }

  static unsigned long ultimoCmdMs = 0;
  unsigned long agora = millis();

  if (agora - ultimoCmdMs < 250UL) {
    server.send(429, "text/plain", "Too Many Requests");
    return;
  }

  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Missing body");
    return;
  }

  String body = server.arg("plain");
  body.trim();

  if (body.length() > 128) {
    server.send(413, "text/plain", "Payload Too Large");
    return;
  }

  if (!ehComandoValidoRapido(body)) {
    server.send(400, "text/plain", "Invalid command");
    return;
  }

  ultimoCmdMs = agora;
  webLog("> " + body);

  if (body == "help") {
    webLog("Comandos: status, help");
  } else if (body == "status") {
    webLogf("Heap livre: %u bytes (min %u) | Uptime: %lus",
            (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), agora / 1000UL);
  } else {
    webLog("JSON recebido (estudo): " + body);
  }

  server.send(200, "text/plain", "OK");
}

void initSerialWeb() {
  const char* headerKeys[] = {"X-Auth-Token", "Authorization"};
  server.collectHeaders(headerKeys, 2);

  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.on("/logs", HTTP_GET, []() {
    if (!estaAutenticado()) {
      server.send(401, "text/plain", "Unauthorized");
      return;
    }
    server.send(200, "text/plain; charset=utf-8", buildLogsText());
  });

  server.on("/cmd", HTTP_POST, handleCmd);

  server.begin();
  webLog("[WEB-SERIAL] Servidor HTTP ativo na porta 80.");
}

void handleSerialWeb() {
  server.handleClient();
}