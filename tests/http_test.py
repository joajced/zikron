import concurrent.futures
import http.client
import json
from pathlib import Path
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
import uuid

executable = str(Path(sys.argv[1]).resolve())

with tempfile.TemporaryDirectory(prefix="zikron-http-") as directory:
    database = str(Path(directory) / "test.sqlite3")
    Path(directory, "index.html").write_text("must not be served")
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]

    def request(method, path, body=None, raw=None):
        connection = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
        try:
            payload = raw if raw is not None else json.dumps(body) if body is not None else None
            connection.request(method, path, payload, {"Content-Type": "application/json"})
            response = connection.getresponse()
            data = response.read()
            return response.status, json.loads(data) if "application/json" in response.getheader("Content-Type", "") else data
        finally:
            connection.close()

    with tempfile.TemporaryFile(mode="w+") as log:
        process = subprocess.Popen([executable, database, str(port)], cwd=directory,
                                   stdout=log, stderr=log)
        try:
            deadline = time.monotonic() + 10
            while True:
                if process.poll() is not None:
                    raise RuntimeError("Server exited during startup")
                try:
                    assert request("GET", "/api/decks/1") == (200, {"id": 1, "name": "Default"})
                    break
                except OSError:
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(0.05)

            status, deck = request("POST", "/api/decks", {"name": "Japanese"})
            assert status == 201, (status, deck)
            assert request("GET", f"/api/decks/{deck['id']}") == (200, deck)
            assert request("GET", "/api/decks/999999")[0] == 404
            status, card = request("POST", "/api/cards", {"deckId": deck["id"]})
            assert status == 201, (status, card)
            assert uuid.UUID(card["id"]).version == 4
            assert card["deckId"] == deck["id"]
            for payload in ({}, {"name": 123}, {"name": " \t"}):
                assert request("POST", "/api/decks", payload)[0] == 400
            assert request("POST", "/api/decks", raw="{invalid")[0] == 400
            for payload in ({}, {"deckId": "1"}, {"deckId": 0}, {"deckId": -1}, {"deckId": 1.5}):
                assert request("POST", "/api/cards", payload)[0] == 400
            assert request("POST", "/api/cards", {"deckId": 999999})[0] == 404
            assert request("GET", "/api/decks")[0] == 405
            assert request("GET", "/missing")[0] == 404
            assert request("GET", "/index.html")[0] == 404
            assert request("GET", "/")[0] == 404
            with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
                responses = list(pool.map(lambda _: request("POST", "/api/cards", {"deckId": deck["id"]}), range(8)))
            assert all(status == 201 for status, _ in responses)
            assert len({body["id"] for _, body in responses}) == 8
            with sqlite3.connect(database) as db:
                assert db.execute("SELECT count(*) FROM cards").fetchone()[0] == 9
                assert db.execute("SELECT name FROM decks WHERE id=?", (deck["id"],)).fetchone()[0] == "Japanese"
            print("HTTP creation, validation, concurrency, and persistence checks passed")
        except BaseException:
            log.seek(0)
            print(log.read(), file=sys.stderr)
            raise
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
