"""Start the isolated Windows playtest instance. Requires MySQL 8.4 and PyMySQL."""
from pathlib import Path
import os
import secrets
import socket
import subprocess
import time

import pymysql

ROOT = Path(__file__).resolve().parents[2] / "PrivateLocal" / "TownDB"
DATA = ROOT / "data"
BASE = Path(os.environ.get("AITOWN_MYSQL_HOME", r"C:\Program Files\MySQL\MySQL Server 8.4"))
SERVER = BASE / "bin" / "mysqld.exe"
PORT = 13308
HOST = "127.0.0.1"


def ensure_player_schema(cur):
    cur.execute(Path(__file__).with_name("schema.sql").read_text(encoding="utf8"))
    cur.execute("SHOW COLUMNS FROM players LIKE 'stamina'")
    if cur.fetchone() is None:
        cur.execute("ALTER TABLE players ADD COLUMN stamina TINYINT UNSIGNED NOT NULL "
                    "DEFAULT 5 CHECK (stamina <= 5)")
    cur.execute("SHOW COLUMNS FROM players LIKE 'meals'")
    if cur.fetchone() is None:
        cur.execute("ALTER TABLE players ADD COLUMN meals JSON NULL")
    for name, kind in (("arrested", "TINYINT"), ("crimes", "INT")):
        cur.execute("SHOW COLUMNS FROM players LIKE %s", (name,))
        if cur.fetchone() is None:
            cur.execute(f"ALTER TABLE players ADD COLUMN {name} {kind} UNSIGNED NOT NULL DEFAULT 0")
    for statement in Path(__file__).with_name("robbery.sql").read_text(encoding="utf8").split(";"):
        if statement.strip():
            cur.execute(statement)
    cur.execute("SHOW COLUMNS FROM merchants LIKE 'market'")
    if cur.fetchone() is None:
        cur.execute("ALTER TABLE merchants ADD COLUMN market VARCHAR(255) NOT NULL DEFAULT ''")


def main():
    if not SERVER.is_file():
        raise RuntimeError("Set AITOWN_MYSQL_HOME to the MySQL 8.4 installation directory")
    ROOT.mkdir(parents=True, exist_ok=True)
    sid = subprocess.check_output(["whoami", "/user", "/fo", "csv", "/nh"], text=True).strip().split('"')[-2]
    subprocess.run(["icacls", str(ROOT), "/inheritance:r", "/grant:r",
                    f"*{sid}:(OI)(CI)F", "*S-1-5-18:(OI)(CI)F"], check=True, stdout=subprocess.DEVNULL)
    admin = ROOT / "admin.key"
    private = ROOT / "server.key"
    init = ROOT / "first_boot.sql"
    with socket.socket() as probe:
        occupied = probe.connect_ex((HOST, PORT)) == 0
    args = [str(SERVER), "--no-defaults", f"--basedir={BASE}", f"--datadir={DATA}",
            f"--log-error={ROOT / 'mysql.log'}", "--innodb-buffer-pool-size=64M", "--performance-schema=OFF",
            "--mysqlx=OFF", "--skip-log-bin", "--max-connections=16", "--key-buffer-size=4M"]
    if not admin.exists():
        if occupied or DATA.exists() or private.exists():
            raise RuntimeError("Existing directory or port in use. Nothing initialized.")
        admin.write_text(secrets.token_hex(32), encoding="ascii")
        private.write_text(secrets.token_hex(32) + "\n" + secrets.token_hex(32), encoding="ascii")
        init.write_text("ALTER USER 'root'@'localhost' IDENTIFIED BY '" + admin.read_text() + "';\n", encoding="ascii")
    if not DATA.exists() and init.exists():
        subprocess.run(args + ["--initialize-insecure"], cwd=ROOT, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
    if not occupied:
        if init.exists():
            args.append(f"--init-file={init}")
        proc = subprocess.Popen(args + [f"--bind-address={HOST}", f"--port={PORT}"], cwd=ROOT,
                                creationflags=subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS,
                                stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(80):
            if proc.poll() is not None:
                raise RuntimeError("MySQL did not start. See PrivateLocal/TownDB/mysql.log")
            with socket.socket() as probe:
                if probe.connect_ex((HOST, PORT)) == 0:
                    break
            time.sleep(.25)
    elif not admin.exists() or not private.exists():
        raise RuntimeError("Missing local instance keys")
    opts = dict(host=HOST, port=PORT, connect_timeout=4, read_timeout=5, autocommit=True, charset="utf8mb4")
    app_key = private.read_text().splitlines()[0]
    with pymysql.connect(**opts, user="root", password=admin.read_text()) as db, db.cursor() as cur:
        cur.execute("SELECT @@datadir")
        if Path(cur.fetchone()[0]).resolve() != DATA.resolve():
            raise RuntimeError("Unexpected instance")
        init.unlink(missing_ok=True)
        cur.execute("CREATE DATABASE IF NOT EXISTS aitown CHARACTER SET utf8mb4")
        cur.execute("USE aitown")
        ensure_player_schema(cur)
        cur.execute("CREATE USER IF NOT EXISTS 'town_game'@'127.0.0.1' IDENTIFIED BY %s", (app_key,))
        cur.execute("GRANT SELECT, UPDATE ON aitown.merchants TO 'town_game'@'127.0.0.1'")
        cur.execute("GRANT SELECT, INSERT ON aitown.robberies TO 'town_game'@'127.0.0.1'")
        if occupied:
            print("Verified local instance and updated player schema.")
            return
        cur.execute("GRANT SELECT, INSERT, UPDATE ON aitown.players TO 'town_game'@'127.0.0.1'")
    with pymysql.connect(**opts, user="town_game", password=app_key, database="aitown") as db, db.cursor() as cur:
        cur.execute("SELECT COUNT(*) FROM players")
        print(f"MySQL ready on {HOST}:{PORT}, players={cur.fetchone()[0]}, pid={proc.pid}")


if __name__ == "__main__":
    main()
