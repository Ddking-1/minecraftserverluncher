#!/usr/bin/env bash
# Installs the lite backend on a plain Debian host.
# Run as root from the lite-server directory: bash deploy/install.sh
set -euo pipefail

APP_DIR=/opt/mc-launcher-lite
SERVICE=mc-launcher-lite

if [ "$(id -u)" -ne 0 ]; then
  echo "Run as root (sudo bash deploy/install.sh)" >&2
  exit 1
fi

if ! command -v go >/dev/null 2>&1; then
  echo "Go is not installed. Install it first (apt install golang-go or from go.dev), then rerun." >&2
  exit 1
fi

id -u mclauncher >/dev/null 2>&1 || useradd --system --home-dir "$APP_DIR" --shell /usr/sbin/nologin mclauncher

mkdir -p "$APP_DIR/data" "$APP_DIR/instance"
(cd "$(dirname "$0")/.." && CGO_ENABLED=0 go build -trimpath -o "$APP_DIR/lite-server" .)
chmod 755 "$APP_DIR/lite-server"

if [ ! -f "$APP_DIR/config.json" ]; then
  cp "$(dirname "$0")/config.example.json" "$APP_DIR/config.json"
  echo "Created $APP_DIR/config.json - edit server.address and server.id, then restart."
fi
chown -R mclauncher:mclauncher "$APP_DIR"

install -m 644 "$(dirname "$0")/$SERVICE.service" "/etc/systemd/system/$SERVICE.service"
systemctl daemon-reload
systemctl enable --now "$SERVICE"

if ! command -v caddy >/dev/null 2>&1; then
  echo "Caddy is not installed. The launcher needs HTTPS. Install Caddy (apt install caddy),"
  echo "copy deploy/Caddyfile to /etc/caddy/Caddyfile with your domain, then: systemctl reload caddy"
fi

echo "Done. Service status: systemctl status $SERVICE"
echo "Instance files to ship go in $APP_DIR/instance (mods/, config/, ...)."
