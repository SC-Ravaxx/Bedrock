"""The service, run for real on a free port with a database in a temporary
folder: python -m unittest test_app (from this folder)"""

import contextlib
import csv
import hashlib
import http.client
import io
import json
import os
import socket
import sqlite3
import stat
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request
import zipfile
from unittest import mock

import app

HUR = "HUR-L1 Green Glade Station"


class Clock:
    """The service's clock (app.time) standing at the second a test sets;
    the rest of the time module as it is"""

    def __init__(self, at):
        self.at = at

    def time(self):
        return float(self.at)

    def __getattr__(self, name):
        return getattr(time, name)


class ServiceTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.store = app.Store(os.path.join(self.folder.name, "refinery.db"))
        self.limiter = app.Limiter(per_address=1000, overall=100000)
        self.rock_limiter = app.Limiter(per_address=1000, overall=100000)
        self.rock_count_limiter = app.Limiter(per_address=100000, overall=1000000)
        self.feedback_limiter = app.FeedbackLimiter(per_hour=1000, per_day=100000, overall=1000000)
        self.debug_limiter = app.FeedbackLimiter(per_hour=1000, per_day=100000, overall=1000000)
        self.server = app.serve(self.store, self.limiter, host="127.0.0.1", port=0, rock_limiter=self.rock_limiter,
                                rock_count_limiter=self.rock_count_limiter, feedback_limiter=self.feedback_limiter,
                                debug_limiter=self.debug_limiter)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.base = "http://127.0.0.1:%d%s" % (self.server.server_address[1], app.PREFIX)
        self.now = int(time.time())
        self.tick = 0

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.folder.cleanup()

    def call(self, path, body=None, kind="application/json", address="203.0.113.1", raw=None, install=None):
        data = raw if raw is not None else (None if body is None else json.dumps(body).encode("utf-8"))
        request = urllib.request.Request(self.base + path, data=data, method="POST" if data is not None else "GET")
        if data is not None:
            request.add_header("Content-Type", kind)
            request.add_header("X-Real-IP", address)
        if install:
            request.add_header("X-Bedrock-Install", install)
        try:
            with urllib.request.urlopen(request, timeout=10) as answer:
                text = answer.read().decode("utf-8")
                return answer.status, (json.loads(text) if answer.headers.get_content_type() == "application/json"
                                       else text)
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read().decode("utf-8"))

    def send(self, address="203.0.113.1", install=None, **changes):
        return self.call("/v1/refinery/observations", self.reading(**changes), address=address, install=install)

    def reading(self, **changes):
        # each a little earlier than the last, so no two are the same reading
        self.tick += 1
        r = {"v": 1, "bedrock": "2.6.7", "game": "4.10.2", "channel": "LIVE", "observed": self.now - 60 - self.tick,
             "station": "Checkmate", "capacity": 106, "workload": "moderate"}
        r.update(changes)
        return r

    def quote(self, **changes):
        # Iron at HUR-L1 by Dinyx: the model yields 1000 * 0.45 * 0.95 * 1.0 = 427.5,
        # costs 1000 * 0.0661463 * 1.05 = 69.5 and takes 1000 * 0.858521 * 0.96 * 12 = 9890 s
        q = {"method": "DINYX_SOLVENTATION", "cost": 80, "seconds": 12000,
             "items": [{"material": "Iron (Ore)", "quantity": 1000, "quality": 874, "yield": 428}]}
        q.update(changes)
        return q

    def stations(self):
        return {s["station"]: s for s in self.call("/v1/refinery/stations")[1]["stations"]}

    def rows(self):
        db = sqlite3.connect(self.store.path)
        db.row_factory = sqlite3.Row
        try:
            return db.execute("SELECT * FROM observations ORDER BY id").fetchall()
        finally:
            db.close()

    # ---------------------------------------------------------------- basics

    def test_health_counts_what_came_in(self):
        self.send()
        self.send(station="<script>")
        code, answer = self.call("/v1/health")
        self.assertEqual(code, 200)
        self.assertEqual(answer["observations"], 1)
        self.assertEqual(answer["today"], {"accepted": 1, "duplicate": 0, "implausible": 0, "limited": 0,
                                           "held": 0, "rejected": 1})

    def test_a_reading_is_kept_once(self):
        body = self.reading()
        self.assertEqual(self.call("/v1/refinery/observations", body), (201, {"ok": True, "stored": True}))
        self.assertEqual(self.call("/v1/refinery/observations", body), (200, {"ok": True, "stored": False}))

    def test_what_a_terminal_cannot_show_is_turned_down(self):
        bad = [
            self.reading(station="<script>"),
            self.reading(capacity=2000000),
            self.reading(capacity=True),
            self.reading(observed=self.now - 10 * 86400),
            self.reading(observed=self.now + 3600),
            self.reading(workload="busy"),
            self.reading(channel="DEV"),
            self.reading(v=2),
            self.reading(bedrock="latest"),
            self.reading(capacity=None, workload=None),
            self.reading(quote=self.quote(items=[])),
            self.reading(quote=self.quote(method="dinyx")),
            self.reading(quote=self.quote(seconds=0)),
            self.reading(quote=self.quote(items=[{"material": "Iron (Ore)", "quantity": -5}])),
            [1, 2, 3],
        ]
        # (each from an address of its own: five from one would hold it back)
        for i, body in enumerate(bad):
            code, answer = self.call("/v1/refinery/observations", body, address="192.0.2.%d" % i)
            self.assertEqual(code, 400, body)
            self.assertFalse(answer["ok"])
        self.assertEqual(self.store.count(), 0)
        self.assertEqual(self.store.counters(app.utc_day(self.now))[app.utc_day(self.now)]["rejected"], len(bad))

    def test_not_json_too_large_or_the_wrong_kind(self):
        self.assertEqual(self.call("/v1/refinery/observations", raw=b"{not json")[0], 400)
        self.assertEqual(self.call("/v1/refinery/observations", self.reading(), kind="text/plain")[0], 415)
        self.assertEqual(self.call("/v1/refinery/observations", raw=b"x" * (app.MAX_BODY + 1))[0], 413)

    def test_unknown_paths(self):
        self.assertEqual(self.call("/v1/nothing")[0], 404)
        self.assertEqual(self.call("/v1/refinery/stations", self.reading())[0], 404)

    # ---------------------------------------------------------------- layer 3: what the game does

    def test_a_quote_that_fits_the_model_comes_back_with_its_items(self):
        self.assertEqual(self.send(station=HUR, quote=self.quote())[0], 201)
        quotes = self.call("/v1/refinery/quotes?days=7")[1]["quotes"]
        self.assertEqual(len(quotes), 1)
        self.assertEqual((quotes[0]["station"], quotes[0]["method"], quotes[0]["cost"], quotes[0]["seconds"]),
                         (HUR, "DINYX_SOLVENTATION", 80, 12000))
        self.assertEqual(quotes[0]["items"], [{"material": "Iron (Ore)", "quantity": 1000, "quality": 874,
                                               "yield": 428}])
        self.assertEqual(self.call("/v1/refinery/quotes?station=Levski")[1]["quotes"], [])
        self.assertEqual(self.call("/v1/refinery/quotes?days=x")[0], 400)

    def test_a_quote_against_the_model_is_kept_but_not_handed_out(self):
        made_up = [
            self.quote(items=[{"material": "Iron (Ore)", "quantity": 1000, "yield": 300}]),   # 0.70 of the model
            self.quote(cost=5000),                                                            # 72 times
            self.quote(seconds=10),                                                           # 0.001 times
            self.quote(items=[{"material": "Iron (Ore)", "quantity": 100, "yield": 900}]),    # more than put in
        ]
        for q in made_up:
            self.assertEqual(self.send(station=HUR, quote=q)[0], 201)   # the sender is not told
        self.assertEqual(self.call("/v1/refinery/quotes")[1]["quotes"], [])
        self.assertEqual([r["plausible"] for r in self.rows()], [0, 0, 0, 0])
        self.assertIn("yields 300 where the model has 428", self.rows()[0]["reason"])
        lines = self.call("/v1/refinery/export.csv")[1].strip().split("\n")
        self.assertEqual(len(lines), 5)
        self.assertTrue(lines[0].startswith("observed,station,known,plausible,reason,"))
        self.assertNotIn("source", lines[0])

    def test_a_material_the_model_does_not_cover_is_judged_by_the_plain_rules_only(self):
        salvage = {"method": "DINYX_SOLVENTATION", "cost": 99999, "seconds": 23000,
                   "items": [{"material": "Construction Salvage", "quantity": 9390, "yield": 9000}]}
        self.assertEqual(self.send(quote=salvage)[0], 201)
        self.assertEqual(self.rows()[0]["plausible"], 1)

    def test_a_workload_level_is_taken_only_at_its_capacities(self):
        # ten readings of "moderate" between 90 and 126 %, from five senders
        for i in range(10):
            self.send(address="198.51.100.%d" % (i % 5), station=HUR if i % 2 else "Checkmate",
                      capacity=90 + 4 * i, workload="moderate")
        self.assertEqual(self.store.ranges(self.now), {"moderate": (94, 122)})
        # what was seen is no bound: 175 % is moderate all the same (MIC-L5, 1 November 2026)
        self.send(address="198.51.100.9", capacity=20, workload="moderate")
        self.send(address="198.51.100.9", station=HUR, capacity=175, workload="moderate")
        rows = self.rows()
        self.assertEqual((rows[-2]["plausible"], rows[-1]["plausible"]), (0, 1))
        self.assertEqual(rows[-2]["reason"], "capacity 20 % where moderate is 100-199 %")

    def test_the_lowest_level_has_no_floor_and_the_highest_no_ceiling_near_what_was_seen(self):
        # the spans of 22 October 2026
        ranges = {"light": (26, 87), "moderate": (105, 162), "extreme": (317, 613)}
        at = lambda capacity, level: {"station": "Levski", "capacity": capacity, "workload": level, "quote": None}
        self.assertEqual(app.judge(at(7, "light"), ranges), "")       # Stanton Gateway (Pyro), quiet
        self.assertEqual(app.judge(at(631, "extreme"), ranges), "")   # Levski, busy
        self.assertEqual(app.judge(at(1200, "extreme"), ranges), "")
        self.assertEqual(app.judge(at(10796, "extreme"), ranges), "capacity 10796 % where extreme was seen up to 613 %")
        self.assertEqual(app.judge(at(10796, "extreme"), {}), "")     # nothing seen yet: no ceiling at all
        self.assertEqual(app.judge(at(150, "light"), ranges), "capacity 150 % where light is under 100 %")
        self.assertEqual(app.judge(at(250, "extreme"), ranges), "capacity 250 % where extreme is from 300 %")
        self.assertEqual(app.judge(at(80, "moderate"), ranges), "capacity 80 % where moderate is 100-199 %")
        self.assertIn("capacity 1 %", app.judge(at(1, "extreme"), ranges))   # Levski, misread on 25 October 2026

    def test_what_others_saw_does_not_move_where_a_level_begins(self):
        # 1 November 2026: Levski's 700 to 1000 % had put extreme's span at 421-908 %,
        # and readings of Green Glade, Wide Forest and Ambitious Dream were turned away
        ranges = {"light": (12, 87), "moderate": (105, 154), "heavy": (228, 278), "extreme": (421, 908)}
        at = lambda capacity, level: {"station": HUR, "capacity": capacity, "workload": level, "quote": None}
        for capacity, level in ((389, "extreme"), (303, "extreme"), (206, "heavy"), (175, "moderate"),
                                (99, "moderate"), (290, "extreme"), (209, "moderate")):
            self.assertEqual(app.judge(at(capacity, level), ranges), "", (capacity, level))
        self.assertEqual(app.judge(at(278, "moderate"), ranges), "capacity 278 % where moderate is 100-199 %")
        self.assertEqual(app.judge(at(289, "extreme"), ranges), "capacity 289 % where extreme is from 300 %")
        self.assertEqual(app.judge(at(210, "moderate"), ranges), "capacity 210 % where moderate is 100-199 %")
        self.assertEqual([app.level_of(c) for c in (0, 99, 100, 199, 200, 299, 300, 931)],
                         ["light", "light", "moderate", "moderate", "heavy", "heavy", "extreme", "extreme"])

    def test_a_quote_may_cost_far_off_the_model_but_not_absurdly(self):
        # the model has 69.5 for this one; terminals asked 0.26 to 9.6 times the model in October 2026
        for cost in (625, 18, 2085):     # 9, a quarter, 30 times
            self.assertEqual(self.send(station=HUR, quote=self.quote(cost=cost))[0], 201)
        self.assertEqual([r["plausible"] for r in self.rows()], [1, 1, 0])

    def test_implausible_readings_are_judged_again_by_the_rules_as_they_stand(self):
        self.send(station=HUR, quote=self.quote(cost=625))
        self.send(station=HUR, quote=self.quote(cost=5000))
        db = sqlite3.connect(self.store.path)
        try:
            with db:   # as the old rules had them
                db.execute("UPDATE observations SET plausible = 0, reason = 'cost 625 where the model has 70'"
                           " WHERE cost = 625")
        finally:
            db.close()
        self.assertEqual(self.store.rejudge(self.now), (2, 1))
        self.assertEqual([r["plausible"] for r in self.rows()], [0, 0])
        self.assertEqual(self.store.rejudge(self.now, really=True), (2, 1))
        self.assertEqual([(r["plausible"], r["reason"]) for r in self.rows()],
                         [(1, None), (0, "cost 5000 where the model has 69")])

    def test_readings_the_learned_spans_turned_away_pass_when_judged_again(self):
        self.send(station=HUR, capacity=389, workload="extreme")
        self.send(station=HUR, capacity=1, workload="extreme")
        db = sqlite3.connect(self.store.path)
        try:
            with db:   # as the spans of 1 November 2026 had it
                db.execute("UPDATE observations SET plausible = 0,"
                           " reason = 'capacity 389 % where extreme was seen at 421-908 %' WHERE capacity = 389")
        finally:
            db.close()
        self.assertEqual(self.store.rejudge(self.now, really=True), (2, 1))
        self.assertEqual([(r["capacity"], r["plausible"], r["reason"]) for r in self.rows()],
                         [(389, 1, None), (1, 0, "capacity 1 % where extreme is from 300 %")])
        self.assertEqual((self.stations()[HUR]["capacity"], self.stations()[HUR]["workload"]), (389, "extreme"))

    def test_levels_that_contradict_the_game_order_judge_nothing(self):
        for i in range(10):
            self.send(address="192.0.2.%d" % i, capacity=150, workload="light")
            self.send(address="192.0.2.%d" % i, station=HUR, capacity=50, workload="moderate")
        db = sqlite3.connect(self.store.path)
        try:
            with db:   # taken, as rules before LEVEL_FROM could have
                db.execute("UPDATE observations SET plausible = 1, reason = NULL")
        finally:
            db.close()
        self.assertEqual(self.store.ranges(self.now), {})

    # ---------------------------------------------------------------- layer 4: several senders

    def test_a_station_now_is_its_newest_reading_backed_by_others(self):
        # sent in turn, each a little older than the one before
        self.send(address="10.0.0.1", capacity=100)
        self.send(address="10.0.0.2", capacity=110)
        self.send(address="10.0.0.3", capacity=300, workload="extreme")
        s = self.stations()["Checkmate"]
        self.assertEqual((s["capacity"], s["workload"], s["sources"], s["confirmed"], s["fresh"]),
                         (100, "moderate", 3, True, True))

    def test_one_newest_reading_against_two_that_agree_is_outvoted(self):
        self.send(address="10.0.0.1", capacity=100, observed=self.now - 600)
        self.send(address="10.0.0.2", capacity=105, observed=self.now - 500)
        self.send(address="10.0.0.3", capacity=300, workload="extreme", observed=self.now - 60)
        s = self.stations()["Checkmate"]
        self.assertEqual((s["capacity"], s["workload"], s["sources"], s["confirmed"], s["observed"]),
                         (105, "moderate", 3, True, self.now - 500))

    def test_a_reading_hours_old_still_confirms(self):
        self.send(address="10.0.0.1", capacity=103, observed=self.now - 2 * 3600)
        self.send(address="10.0.0.2", capacity=124, observed=self.now - 60)
        s = self.stations()["Checkmate"]
        self.assertEqual((s["capacity"], s["workload"], s["sources"], s["confirmed"]), (124, "moderate", 2, True))

    def test_one_sender_counts_once_and_alone_does_not_confirm(self):
        self.send(address="10.0.0.1", capacity=100, observed=self.now - 600)
        self.send(address="10.0.0.1", capacity=240, observed=self.now - 300, workload="heavy")
        s = self.stations()["Checkmate"]
        self.assertEqual((s["capacity"], s["workload"], s["sources"], s["confirmed"]), (240, "heavy", 1, False))

    def test_a_station_read_without_its_workload_shows_the_one_its_capacity_gives(self):
        # Levski, 1 November 2026: 982 % extreme, then 931 % with the line under it not read
        self.send(station="Levski", capacity=982, workload="extreme", observed=self.now - 2700)
        self.send(station="Levski", capacity=931, workload=None, observed=self.now - 60)
        s = self.stations()["Levski"]
        self.assertEqual((s["capacity"], s["workload"], s["workload_read"]), (931, "extreme", False))
        self.send(capacity=106)
        s = self.stations()["Checkmate"]
        self.assertEqual((s["capacity"], s["workload"], s["workload_read"]), (106, "moderate", True))
        self.send(station=HUR, capacity=None, workload="heavy")
        s = self.stations()[HUR]
        self.assertEqual((s["capacity"], s["workload"], s["workload_read"]), (None, "heavy", True))

    def test_an_old_reading_shows_as_not_fresh(self):
        self.send(capacity=80, workload="light", observed=self.now - 4 * 3600)
        s = self.stations()["Checkmate"]
        self.assertEqual((s["capacity"], s["fresh"], s["sources"], s["confirmed"]), (80, False, 0, False))

    def test_a_station_not_listed_is_kept_but_not_shown(self):
        self.assertEqual(self.send(station="New Refinery 7")[0], 201)
        self.assertEqual(self.stations(), {})
        self.assertEqual(self.rows()[0]["known"], 0)

    def test_one_sender_reports_a_station_only_so_often(self):
        for i in range(app.STATION_READINGS_PER_HOUR):
            self.assertEqual(self.send(address="10.9.9.9")[0], 201)
        self.assertEqual(self.send(address="10.9.9.9")[0], 429)
        self.assertEqual(self.send(address="10.9.9.9", station=HUR)[0], 201)
        self.assertEqual(self.send(address="10.9.9.8")[0], 201)

    def test_the_rate_limit_is_per_address(self):
        self.limiter.per_address = 3
        for i in range(3):
            self.assertEqual(self.send(address="192.0.2.1")[0], 201)
        self.assertEqual(self.send(address="192.0.2.1")[0], 429)
        self.assertEqual(self.send(address="192.0.2.2")[0], 201)
        self.assertTrue(all(len(k) == 32 for k in self.limiter.seen))

    # ---------------------------------------------------------------- layer 5: senders apart, no addresses

    def test_senders_are_told_apart_by_a_token_that_names_no_address(self):
        self.send(address="198.51.100.7")
        self.send(address="198.51.100.7", station=HUR)
        self.send(address="198.51.100.8")
        a, b, c = [r["source"] for r in self.rows()]
        self.assertEqual(a, b)
        self.assertNotEqual(a, c)
        self.assertEqual(len(a), 16)
        with open(self.store.path, "rb") as f:
            self.assertNotIn(b"198.51.100", f.read())

    def test_tokens_and_salts_go_after_two_days(self):
        self.send()
        self.store.prune(self.now + 3600)
        self.assertIsNotNone(self.rows()[0]["source"])
        self.store.prune(self.now + 49 * 3600)
        self.assertIsNone(self.rows()[0]["source"])
        self.assertNotIn(app.utc_day(self.now), self.store.salts)

    def test_the_log_names_no_address(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.send(address="198.51.100.7")
            self.call("/v1/health")
        self.assertIn("POST", err.getvalue())
        self.assertNotIn("198.51.100.7", err.getvalue())
        self.assertNotIn("127.0.0.1", err.getvalue())

    # ---------------------------------------------------------------- layer 7: taking out, keeping

    def test_purge_counts_first_and_takes_out_only_when_told(self):
        self.send(station=HUR, quote=self.quote(cost=5000))       # implausible
        self.send(station=HUR, quote=self.quote())                 # plausible
        self.send()
        since, until = self.now - 3600, self.now
        self.assertEqual(self.store.purge(since, until), 3)
        self.assertEqual(self.store.purge(since, until, station=HUR, implausible_only=True), 1)
        self.assertEqual(self.store.count(), 3)
        self.assertEqual(self.store.purge(since, until, station=HUR, implausible_only=True, really=True), 1)
        self.assertEqual(self.store.count(), 2)
        db = sqlite3.connect(self.store.path)
        try:
            self.assertEqual(db.execute("SELECT COUNT(*) FROM quote_items").fetchone()[0], 1)
        finally:
            db.close()

    def test_purge_and_stats_from_the_command_line(self):
        self.send()
        out = io.StringIO()
        app.DB_PATH, kept = self.store.path, app.DB_PATH
        try:
            with contextlib.redirect_stdout(out):
                app.main(["--purge", "--since", str(self.now - 3600)])
                app.main(["--stats"])
                app.main(["--purge", "--since", "2026-01-01T00:00", "--yes"])
        finally:
            app.DB_PATH = kept
        text = out.getvalue()
        self.assertIn("1 reading would be taken out", text)
        self.assertIn("accepted 1", text)
        self.assertIn("1 reading taken out", text)
        self.assertEqual(self.store.count(), 0)

    def test_backup_is_a_whole_copy(self):
        self.send(station=HUR, quote=self.quote())
        target = os.path.join(self.folder.name, "copy.db")
        self.store.backup(target)
        db = sqlite3.connect(target)
        try:
            self.assertEqual(db.execute("SELECT COUNT(*) FROM observations").fetchone()[0], 1)
            self.assertEqual(db.execute("SELECT COUNT(*) FROM quote_items").fetchone()[0], 1)
        finally:
            db.close()

    # ---------------------------------------------------------------- what was asked, counted

    def get(self, path, address=None, agent=None, install=None):
        request = urllib.request.Request(self.base + path)
        if address:
            request.add_header("X-Real-IP", address)
        if agent:
            request.add_header("User-Agent", agent)
        if install:
            request.add_header("X-Bedrock-Install", install)
        try:
            with urllib.request.urlopen(request, timeout=10) as answer:
                return answer.status, json.loads(answer.read().decode("utf-8"))
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read().decode("utf-8"))

    def test_requests_are_counted_by_route_version_and_install(self):
        windows, linux = "Bedrock/2.6.6 (Windows)", "Bedrock/2.6.5.2 (Linux)"
        self.get("/v1/refinery/stations", "198.51.100.7", windows)
        self.get("/v1/refinery/stations", "198.51.100.7", windows)
        self.get("/v1/refinery/stations", "198.51.100.8", linux)
        self.get("/v1/refinery/quotes", "198.51.100.8", "curl/8.0")
        self.get("/v1/refinery/stations")          # from inside: the health check, the admin view
        self.send(address="198.51.100.7")
        self.send(address="198.51.100.7", station=HUR)
        code, stats = self.get("/v1/stats")
        self.assertEqual(code, 200)
        today = stats["counters"][app.utc_day(time.time())]
        self.assertEqual(today["req:stations"], 3)
        self.assertEqual(today["clients"], 2)
        self.assertEqual(today["req:quotes"], 1)
        self.assertEqual(today["req:observations"], 2)
        self.assertEqual(today["senders"], 1)
        self.assertEqual((today["agent:2.6.6"], today["agent:2.6.5.2"]), (2, 1))
        self.assertEqual((today["platform:windows"], today["platform:linux"]), (2, 1))
        self.assertEqual(today["agent:other"], 3)  # curl, and the readings' Python
        self.assertEqual(stats["hours"][app.utc_hour(time.time())]["req:stations"], 3)
        self.assertEqual(stats["came_in"][app.utc_day(time.time())]["readings"], 2)
        self.assertEqual(stats["read"]["Checkmate"]["readings"], 1)
        with open(self.store.path, "rb") as f:
            self.assertNotIn(b"198.51.100", f.read())

    def test_the_stats_are_not_handed_out_through_nginx(self):
        self.assertEqual(self.get("/v1/stats", "198.51.100.7")[0], 404)
        code, stats = self.get("/v1/stats?days=7")
        self.assertEqual((code, stats["days"]), (200, 7))
        self.assertEqual(self.get("/v1/stats?days=x")[0], 400)

    def test_hourly_counts_go_after_two_weeks_and_the_installs_seen_after_the_day(self):
        self.get("/v1/refinery/stations", "198.51.100.7")
        self.store.prune(self.now + 15 * 86400)
        db = sqlite3.connect(self.store.path)
        try:
            self.assertEqual(db.execute("SELECT COUNT(*) FROM hourly").fetchone()[0], 0)
            self.assertEqual(db.execute("SELECT COUNT(*) FROM counters WHERE name = 'req:stations'").fetchone()[0], 1)
        finally:
            db.close()
        self.assertEqual(self.store.seen, {})

    # ---------------------------------------------------------------- the install's number

    ONE, OTHER = "0123456789abcdef0123456789abcdef", "fedcba9876543210fedcba9876543210"

    def test_installs_are_counted_by_their_number_and_readings_told_apart_by_the_address(self):
        self.send(address="198.51.100.7", install=self.ONE)
        self.send(address="198.51.100.7", install=self.OTHER)
        self.send(address="198.51.100.7", install="NOT-A-NUMBER")   # as an older Bedrock: by its address
        self.get("/v1/refinery/stations", "198.51.100.7", install=self.ONE)
        self.get("/v1/refinery/stations", "198.51.100.7", install=self.OTHER)
        self.get("/v1/refinery/stations", "198.51.100.7", install=self.ONE)
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["senders"], today["clients"]), (3, 2))
        # a number is easily made up: the readings keep their address's token,
        # so one address does not pass for several senders
        self.assertEqual(len({r["source"] for r in self.rows()}), 1)
        kept = b"".join(open(p, "rb").read() for p in (self.store.path, self.store.path + "-wal")
                        if os.path.exists(p))
        self.assertNotIn(self.ONE.encode(), kept)
        self.assertNotIn(b"198.51.100", kept)

    def test_an_install_that_sends_what_does_not_fit_is_held_back(self):
        for _ in range(app.MISFITS_PER_HOUR):
            self.assertEqual(self.send(install=self.ONE, station=HUR, quote=self.quote(cost=5000))[0], 201)
        code, answer = self.send(install=self.ONE)
        self.assertEqual(code, 429)
        self.assertIn("did not fit", answer["error"])
        # ...from another address too, and so is its address with another number
        self.assertEqual(self.send(address="198.51.100.9", install=self.ONE)[0], 429)
        self.assertEqual(self.send(install=self.OTHER)[0], 429)
        self.assertEqual(self.send(address="198.51.100.9", install=self.OTHER)[0], 201)
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["implausible"], today["held"], today["accepted"]), (app.MISFITS_PER_HOUR, 3, 1))

    def test_what_did_not_fit_holds_back_for_ten_minutes_and_is_forgotten_after_an_hour(self):
        misfits = app.Misfits(per_hour=3, hold=600)
        misfits.add(["203.0.113.1", "install:x"], 1000)
        misfits.add(["203.0.113.1", "install:x"], 1000)
        self.assertFalse(misfits.held(["203.0.113.1", "install:x"], 1001))
        misfits.add(["198.51.100.9", "install:x"], 1002)                  # x's third, from elsewhere
        self.assertTrue(misfits.held(["192.0.2.5", "install:x"], 1003))   # by its number
        self.assertFalse(misfits.held(["203.0.113.1", "install:y"], 1003))
        self.assertFalse(misfits.held(["192.0.2.5", "install:x"], 1602))  # ten minutes on
        misfits.add(["203.0.113.1"], 4700)                                # its two of an hour ago are gone
        self.assertFalse(misfits.held(["203.0.113.1"], 4701))
        for _ in range(3):
            misfits.add(["203.0.113.1"], 4800)                            # turned down, or not: the same
        self.assertTrue(misfits.held(["203.0.113.1", "install:z"], 4801))

    # ---------------------------------------------------------------- rock scans

    SESSION = "9f3a1c2b7d4e6f80"
    BARE = ",".join([""] * 8)    # resistance to implausible, none of them read

    def rock(self, **changes):
        # Taranite in Pyro as a Prospector's panel showed it, each a little
        # earlier than the last, so no two are the same rock
        self.tick += 1
        r = {"observed": self.now - 60 - self.tick, "ore": "Taranite", "mass": 25005, "scu": 32.38,
             "resistance": 36, "printed": "white", "instability": 302.71, "range": 27, "ship": "prospector",
             "place": "Pyro - Pyro II",
             "parts": [{"ore": "Taranite", "percent": 9.37, "quality": 957},
                       {"ore": "Taranite", "percent": 38.51, "quality": 310},
                       {"inert": True, "percent": 52.11}]}
        r.update(changes)
        return r

    def batch(self, rocks, **changes):
        b = {"v": 1, "bedrock": "3.0.3", "game": "4.10.2", "channel": "LIVE", "session": self.SESSION, "rocks": rocks}
        b.update(changes)
        return b

    def send_rocks(self, rocks, address="203.0.113.1", install=None, **changes):
        return self.call("/v1/rocks/observations", self.batch(rocks, **changes), address=address, install=install)

    def rock_rows(self):
        db = sqlite3.connect(self.store.path)
        db.row_factory = sqlite3.Row
        try:
            return db.execute("SELECT * FROM rocks ORDER BY id").fetchall()
        finally:
            db.close()

    def today(self):
        return self.store.counters(app.utc_day(time.time()))[app.utc_day(time.time())]

    def test_a_batch_of_rocks_is_kept_once(self):
        body = self.batch([self.rock(), self.rock()])
        self.assertEqual(self.call("/v1/rocks/observations", body), (201, {"ok": True, "stored": 2, "duplicates": 0}))
        self.assertEqual(self.call("/v1/rocks/observations", body), (200, {"ok": True, "stored": 0, "duplicates": 2}))
        rows = self.rock_rows()
        self.assertEqual(len(rows), 2)
        r = rows[0]
        self.assertEqual((r["observed"], r["session"], r["bedrock"], r["game"], r["channel"], r["ore"], r["mass"],
                          r["scu"], r["resistance"], r["printed"], r["instability"], r["range_m"], r["ship"],
                          r["place"], r["implausible"]),
                         (body["rocks"][0]["observed"], self.SESSION, "3.0.3", "4.10.2", "LIVE", "Taranite", 25005,
                          32.38, 36, "white", 302.71, 27, "prospector", "Pyro - Pyro II", None))
        self.assertEqual(r["parts"], '[{"ore":"Taranite","percent":9.37,"quality":957},'
                                     '{"ore":"Taranite","percent":38.51,"quality":310},{"inert":true,"percent":52.11}]')
        self.assertEqual(len(r["source"]), 16)
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["req:rocks"], today["rocks:accepted"], today["rocks:duplicate"], today["rock-senders"]),
                         (2, 2, 2, 1))
        self.assertNotIn("rocks:implausible", today)
        self.assertNotIn("accepted", today)     # the refinery's own counts stay apart

    def test_what_was_not_read_is_kept_as_nothing(self):
        bare = {"observed": self.now - 30, "ore": "Quartz", "mass": 9520, "scu": 26.4, "resistance": -1,
                "instability": -1}
        blank = self.rock(resistance=-1, instability=-1, printed="", range=0, ship="", place="", parts=[])
        # at density 1, but -1 is not read, not 0: no first picture of the panel
        unread = self.rock(mass=4629, scu=32.4, resistance=-1, instability=-1, parts=[])
        self.assertEqual(self.send_rocks([bare, blank, unread], game=None, channel=None)[0], 201)
        for r in self.rock_rows():
            self.assertEqual((r["game"], r["channel"], r["resistance"], r["instability"], r["implausible"]),
                             (None, None, None, None, None))
        self.assertEqual([(r["printed"], r["range_m"], r["ship"], r["place"], r["parts"]) for r in self.rock_rows()[:2]],
                         [(None, None, None, None, None)] * 2)

    def test_every_ship_whose_panel_bedrock_reads_is_taken(self):
        # the Gatac Hyun as well, since Bedrock 3.0.5 reads its panel
        rocks = [self.rock(ship=ship) for ship in ("prospector", "mole", "golem", "hyun")]
        self.assertEqual(self.send_rocks(rocks)[0], 201)
        self.assertEqual([r["ship"] for r in self.rock_rows()], ["prospector", "mole", "golem", "hyun"])

    def test_a_batch_that_does_not_fit_the_format_is_turned_down_whole(self):
        bad = [
            self.batch([self.rock()], v=2),
            self.batch([self.rock()], session="9F3A1C2B7D4E6F80"),
            self.batch([self.rock()], session="9f3a1c2b7d4e6f8"),
            self.batch([self.rock()], session=None),
            self.batch([self.rock() for _ in range(51)]),
            self.batch([]),
            self.batch([self.rock(), self.rock(ore="Unobtainium")]),     # one rock wrong, none kept
            self.batch([self.rock(observed=self.now - 4 * 86400)]),
            self.batch([self.rock(mass=0)]),
            self.batch([self.rock(scu="32.38")]),
            self.batch([self.rock(resistance=-2)]),
            self.batch([self.rock(instability=None)]),
            self.batch([self.rock(printed="green")]),
            self.batch([self.rock(ship="carrack")]),
            self.batch([self.rock(range=2001)]),
            self.batch([self.rock(place="Pyro " + "I" * 60)]),
            self.batch([self.rock(parts=[{"inert": True, "percent": 11}] * 9)]),
            self.batch([self.rock(parts=[{"ore": "Taranite", "percent": 9.37}])]),
            self.batch([self.rock(parts=[{"ore": "Hadanite", "percent": 9.37, "quality": 500}])]),
            self.batch([self.rock(parts=[{"inert": "yes", "percent": 52.11}])]),
            [self.rock()],
        ]
        # (each from an address of its own: five from one would hold it back)
        for i, body in enumerate(bad):
            code, answer = self.call("/v1/rocks/observations", body, address="192.0.2.%d" % i)
            self.assertEqual(code, 400, json.dumps(body)[:200])
            self.assertFalse(answer["ok"])
        self.assertEqual(self.call("/v1/rocks/observations", raw=b"{not json", address="192.0.2.99")[0], 400)
        self.assertEqual(self.call("/v1/rocks/observations", raw=b"[" * 60000, address="192.0.2.98")[0], 400)
        self.assertEqual(self.store.rock_count(), 0)
        today = self.today()
        self.assertEqual(today["rocks:rejected"], len(bad) + 2)
        self.assertEqual((today["rocks:rejected:session"], today["rocks:rejected:ore"], today["rocks:rejected:json"]),
                         (3, 2, 2))
        self.assertNotIn("rejected", today)

    def test_a_batch_may_be_larger_than_a_refinery_reading_up_to_64_kb(self):
        body = json.dumps(self.batch([self.rock() for _ in range(50)])).encode("utf-8")
        self.assertGreater(len(body), app.MAX_BODY)
        self.assertEqual(self.call("/v1/refinery/observations", raw=body)[0], 413)    # its 16 KB stay
        self.assertEqual(self.call("/v1/rocks/observations", raw=body),
                         (201, {"ok": True, "stored": 50, "duplicates": 0}))
        self.assertEqual(self.call("/v1/rocks/observations", raw=b"x" * (app.MAX_ROCK_BODY + 1))[0], 413)
        self.assertEqual(self.call("/v1/rocks/observations", self.batch([self.rock()]), kind="text/plain")[0], 415)

    def test_rocks_whose_figures_do_not_fit_together_are_kept_but_marked(self):
        rocks = [
            self.rock(),                                                              # as the panel read it
            self.rock(ore="Ice", mass=76, scu=0.54, resistance=0, instability=0, parts=[]),   # ice: density 1
            self.rock(mass=90000, scu=60),
            self.rock(mass=1000, scu=10),                                             # density 0.7
            self.rock(ore="Ice", mass=1000, scu=1, parts=[]),                         # density 7
            self.rock(mass=4629, scu=32.4, resistance=0, instability=0, parts=[]),    # the panel's first picture
            self.rock(parts=[{"ore": "Taranite", "percent": 9.37, "quality": 957}, {"inert": True, "percent": 52.11}]),
            # 958: no Taranite comes out at that
            self.rock(parts=[{"ore": "Taranite", "percent": 9.37, "quality": 958},
                             {"ore": "Taranite", "percent": 38.51, "quality": 310}, {"inert": True, "percent": 52.11}]),
        ]
        # the sender is not told
        self.assertEqual(self.send_rocks(rocks), (201, {"ok": True, "stored": 8, "duplicates": 0}))
        self.assertEqual([r["implausible"] for r in self.rock_rows()],
                         [None, None, "bigger than any rock", "lighter than its volume", "heavier than its parts",
                          "not scanned yet", "parts do not add up", "a quality its ore does not have"])
        today = self.today()
        self.assertEqual((today["rocks:accepted"], today["rocks:implausible"]), (2, 6))

    def test_rocks_at_the_edges_of_what_the_game_makes_fit(self):
        def at(ore, mass, scu, resistance=20, instability=50, parts=()):
            return app.judge_rock({"ore": ore, "mass": mass, "scu": scu, "resistance": resistance,
                                   "instability": instability, "parts": list(parts)})
        self.assertEqual(at("Gold", 30100, 10), "")                  # all of it gold: density 21.07
        self.assertEqual(at("Gold", 30800, 10), "heavier than its parts")
        self.assertEqual(at("Quartz", 143, 1.0), "")                 # density 1: 142.857 kg, printed as 143
        self.assertEqual(at("Quartz", 138, 1.0), "lighter than its volume")
        self.assertEqual(at("Ice", 1, 0.01, 0, 0), "")               # the smallest figures the panel shows
        self.assertEqual(at("Quartz", 3571, 10, 0, 0), "")           # no resistance, but scanned: density 2.5
        self.assertEqual(at("Quartz", 1429, 10, 0, 0), "not scanned yet")
        self.assertEqual(at("Quartz", 1429, 10, 0, 1), "")
        self.assertEqual(at("Taranite", 82908, 59.22), "")           # the largest rock model, at density 9.8
        self.assertEqual(at("Iron", 7000, 10, parts=[{"inert": True, "percent": 100.4}]), "")
        self.assertEqual(at("Iron", 7000, 10, parts=[{"inert": True, "percent": 97.9}]), "parts do not add up")
        # each quality one its ore has: Iron at 664 and 325, as a panel showed them
        iron = [{"ore": "Iron", "percent": 10.55, "quality": 664}, {"ore": "Iron", "percent": 36.10, "quality": 325},
                {"inert": True, "percent": 53.35}]
        self.assertEqual(at("Iron", 7000, 10, parts=iron), "")
        iron[1] = dict(iron[1], quality=326)
        self.assertEqual(at("Iron", 7000, 10, parts=iron), "a quality its ore does not have")
        self.assertEqual(sorted(app.ORE_QUALITIES), sorted(app.ROCK_ORES))
        self.assertTrue(all(len(set(values)) == 8 for values in app.ORE_QUALITIES.values()))

    def test_rocks_that_do_not_fit_hold_no_one_back_but_batches_turned_down_do(self):
        for _ in range(app.MISFITS_PER_HOUR + 1):
            self.assertEqual(self.send_rocks([self.rock(mass=1000, scu=10)], install=self.ONE)[0], 201)
        for _ in range(app.MISFITS_PER_HOUR):
            self.assertEqual(self.send_rocks([self.rock()], install=self.ONE, v=2)[0], 400)
        code, answer = self.send_rocks([self.rock()], install=self.ONE)
        self.assertEqual(code, 429)
        self.assertIn("did not fit", answer["error"])
        # ...and its refinery readings with them: an install is held back once
        self.assertEqual(self.send(install=self.ONE)[0], 429)
        today = self.today()
        self.assertEqual((today["rocks:implausible"], today["rocks:rejected"], today["rocks:held"], today["held"]),
                         (app.MISFITS_PER_HOUR + 1, app.MISFITS_PER_HOUR, 1, 1))

    def test_rocks_have_a_limit_of_their_own(self):
        self.rock_limiter.per_address = 3
        for _ in range(3):
            self.assertEqual(self.send_rocks([self.rock()], address="192.0.2.1")[0], 201)
        self.assertEqual(self.send_rocks([self.rock()], address="192.0.2.1"),
                         (429, {"ok": False, "error": "too many reports, try again later"}))
        self.assertEqual(self.send_rocks([self.rock()], address="192.0.2.2")[0], 201)
        self.assertEqual(self.send(address="192.0.2.1")[0], 201)    # the refinery's limit is another
        today = self.today()
        self.assertEqual(today["rocks:limited"], 1)
        self.assertNotIn("limited", today)

    def test_rocks_are_counted_as_rocks_as_well(self):
        self.rock_count_limiter.per_address = 5
        self.assertEqual(self.send_rocks([self.rock() for _ in range(3)], address="192.0.2.1")[0], 201)
        # three more would be six: the whole batch waits
        self.assertEqual(self.send_rocks([self.rock() for _ in range(3)], address="192.0.2.1"),
                         (429, {"ok": False, "error": "too many rocks, try again later"}))
        self.assertEqual(self.send_rocks([self.rock() for _ in range(2)], address="192.0.2.1")[0], 201)
        self.assertEqual(self.send_rocks([self.rock()], address="192.0.2.1")[0], 429)
        self.assertEqual(self.send_rocks([self.rock() for _ in range(5)], address="192.0.2.2")[0], 201)
        self.assertEqual(self.store.rock_count(), 10)
        self.assertEqual(self.today()["rocks:limited"], 2)
        # ...and an hour on, the first three are let go, the two after them not yet
        limiter = app.Limiter(per_address=5, overall=100)
        self.assertTrue(limiter.allow("192.0.2.1", 1000, 3))
        self.assertFalse(limiter.allow("192.0.2.1", 1001, 3))
        self.assertTrue(limiter.allow("192.0.2.1", 1001, 2))
        self.assertTrue(limiter.allow("192.0.2.1", 4600, 3))
        self.assertFalse(limiter.allow("192.0.2.1", 4600, 1))

    def test_each_rock_says_which_of_its_senders_rocks_of_the_day_it_was(self):
        first = [self.rock(), self.rock()]
        self.send_rocks(first, address="198.51.100.7")
        self.send_rocks(first + [self.rock()], address="198.51.100.7")     # the two again: not counted again
        self.send_rocks([self.rock()], address="198.51.100.8")
        self.send_rocks([self.rock()], address="198.51.100.7", install=self.ONE)
        self.assertEqual([r["sender_nth"] for r in self.rock_rows()], [1, 2, 3, 1, 4])
        # another day, another token: counted from one again
        tomorrow = self.now + 86400
        batch = app.validate_rocks(self.batch([self.rock()]), self.now)
        self.store.add_rocks(batch, tomorrow, self.store.source("198.51.100.7", tomorrow), [""])
        self.assertEqual(self.rock_rows()[-1]["sender_nth"], 1)

    def test_rocks_lose_the_senders_token_after_two_days_and_stay(self):
        self.send_rocks([self.rock()], address="198.51.100.7", install=self.ONE)
        self.send(address="198.51.100.7")
        self.assertEqual(self.rock_rows()[0]["source"], self.rows()[0]["source"])    # a reading's token
        self.store.prune(self.now + 3600)
        self.assertIsNotNone(self.rock_rows()[0]["source"])
        self.store.prune(self.now + 49 * 3600)
        self.assertIsNone(self.rock_rows()[0]["source"])
        self.assertEqual(self.store.rock_count(), 1)
        kept = b""
        for path in (self.store.path, self.store.path + "-wal"):
            if os.path.exists(path):
                with open(path, "rb") as f:
                    kept += f.read()
        self.assertNotIn(b"198.51.100", kept)
        self.assertNotIn(self.ONE.encode(), kept)

    def test_the_rocks_are_for_the_operator_alone(self):
        rock = self.rock()
        ice = self.rock(ore="Ice", mass=76, scu=0.54, resistance=-1, instability=-1, printed="", range=0, ship="",
                        place="", parts=[])
        self.send_rocks([rock, ice])
        self.assertEqual(self.get("/v1/rocks/export.csv", "198.51.100.7"), (404, {"ok": False, "error": "not found"}))
        code, text = self.call("/v1/rocks/export.csv")
        self.assertEqual(code, 200)
        lines = text.split("\n")
        self.assertEqual(lines[0], "id,received,observed,bedrock,game,channel,session,sender_nth,ore,mass,scu,"
                                   "resistance,printed,instability,range_m,ship,place,parts,implausible")
        self.assertEqual(lines[1].split(",", 3)[2:], [
            app.utc_iso(rock["observed"]), "3.0.3,4.10.2,LIVE,9f3a1c2b7d4e6f80,1,Taranite,25005,32.38,36,white,"
            "302.71,27,prospector,Pyro - Pyro II,Taranite 9.37 957; Taranite 38.51 310; inert 52.11,"])
        self.assertTrue(lines[2].endswith(",Ice,76,0.54," + self.BARE), lines[2])
        self.assertEqual(len(lines), 4)
        self.assertEqual(self.today()["req:rocks-export"], 1)       # the one through nginx
        # ...and the same from the command line
        target = os.path.join(self.folder.name, "rocks.csv")
        out = io.StringIO()
        app.DB_PATH, kept = self.store.path, app.DB_PATH
        try:
            with contextlib.redirect_stdout(out):
                app.main(["--rocks-export", target])
        finally:
            app.DB_PATH = kept
        self.assertIn("2 rocks written to", out.getvalue())
        with open(target, encoding="utf-8", newline="") as f:
            self.assertEqual(f.read(), text)

    def test_health_counts_the_rocks(self):
        self.send_rocks([self.rock(), self.rock()])
        code, answer = self.call("/v1/health")
        self.assertEqual((code, answer["observations"], answer["rocks"]), (200, 0, 2))

    def test_a_database_from_before_the_rocks_gets_their_table(self):
        self.send()
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("DROP TABLE rocks")
        finally:
            db.close()
        app.Store(self.store.path)
        self.assertEqual(self.send_rocks([self.rock()])[0], 201)
        self.assertEqual((self.store.count(), self.store.rock_count()), (1, 1))

    # ---------------------------------------------------------------- feedback

    def message(self, **changes):
        # each with a text of its own, so no two are the same message
        self.tick += 1
        m = {"text": "The rock panel shows no list.\nMOLE, pilot seat (%d)." % self.tick, "name": "Rockhound",
             "version": "3.0.4", "game": 41003, "channel": "LIVE", "os": "windows"}
        m.update(changes)
        return m

    def send_feedback(self, address="203.0.113.1", install=None, **changes):
        return self.call("/v1/feedback", self.message(**changes), address=address, install=install)

    def feedback_rows(self):
        db = sqlite3.connect(self.store.path)
        db.row_factory = sqlite3.Row
        try:
            return db.execute("SELECT * FROM feedback ORDER BY id").fetchall()
        finally:
            db.close()

    def test_a_message_is_kept_as_it_was_written(self):
        # line breaks, an empty line, an umlaut and an emoji - as UTF-8, the way Bedrock sends it
        text = "Since 4.10.3 the list stays empty.\n\nL\u00e4uft nicht \U0001f44d\n  MOLE, pilot seat"
        body = self.message(text=text, name="J\u00e4ger \U0001f680")
        raw = json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.assertIn("L\u00e4uft nicht \U0001f44d".encode("utf-8"), raw)
        self.assertEqual(self.call("/v1/feedback", raw=raw, install=self.ONE), (201, {"ok": True, "stored": True}))
        # ...and escaped, as json.dumps has it
        self.assertEqual(self.send_feedback(text=text + "!", install=self.ONE), (201, {"ok": True, "stored": True}))
        first, second = self.feedback_rows()
        self.assertEqual((first["install"], first["name"], first["text"], first["version"], first["game"],
                          first["channel"], first["os"]),
                         (self.ONE, "J\u00e4ger \U0001f680", text, "3.0.4", 41003, "LIVE", "windows"))
        self.assertEqual(second["text"], text + "!")
        self.assertTrue(self.now <= first["received"] <= time.time() + 1)
        self.assertEqual(len(first["source"]), 16)
        today = self.today()
        self.assertEqual((today["req:feedback"], today["feedback:accepted"], today["feedback-senders"]), (2, 2, 1))
        self.assertNotIn("accepted", today)     # the readings' own counts stay apart

    def test_a_message_needs_its_text_and_bedrocks_version_only(self):
        self.assertEqual(self.call("/v1/feedback", {"text": "  No list on the MOLE. \n", "version": "3.0.4"})[0], 201)
        # nothing given, in the ways there are to say so - and what a newer Bedrock may add is left aside
        self.assertEqual(self.send_feedback(name="  ", game=0, channel="", os="", shots=[1, 2], v=2)[0], 201)
        self.assertEqual(self.send_feedback(name=None, game=None, channel=None, os=None)[0], 201)
        for row in self.feedback_rows():
            self.assertEqual((row["install"], row["name"], row["game"], row["channel"], row["os"]),
                             (None, None, None, None, None))
        self.assertEqual(self.feedback_rows()[0]["text"], "No list on the MOLE.")
        # trimmed, the text and the name; what is inside stays, a tab as a space
        self.assertEqual(self.send_feedback(text="\n  Two lines \n here.  \n\n", name="  Rock\thound ", channel=" PTU ",
                                            os="linux", game=41003.0)[0], 201)
        row = self.feedback_rows()[-1]
        self.assertEqual((row["text"], row["name"], row["channel"], row["os"], row["game"]),
                         ("Two lines \n here.", "Rock hound", "PTU", "linux", 41003))

    def test_a_line_break_is_kept_however_it_was_written(self):
        # a Windows edit field's CR LF, a rich edit's CR and its Shift+Enter (VT), and the rest; a tab is a space
        self.assertEqual(self.send_feedback(text="a\r\nb\rc\x0bd\x0ce\x85f\u2028g\u2029h\n\ni\tj")[0], 201)
        self.assertEqual(self.feedback_rows()[0]["text"], "a\nb\nc\nd\ne\nf\ng\nh\n\ni j")

    def test_the_same_message_from_the_same_sender_is_kept_once(self):
        body = self.message()

        def post(address="203.0.113.1", install=None, **changes):
            return self.call("/v1/feedback", dict(body, **changes), address=address, install=install)
        self.assertEqual(post(install=self.ONE), (201, {"ok": True, "stored": True}))
        self.assertEqual(post(install=self.ONE), (200, {"ok": True, "stored": False}))
        # the install is the sender, wherever it writes from and whatever else it says
        self.assertEqual(post("198.51.100.9", self.ONE, name="Someone else", os="linux")[0], 200)
        # ...and written another way it is the same text
        self.assertEqual(post(install=self.ONE, text="  " + body["text"].replace("\n", "\r\n") + "\n")[0], 200)
        self.assertEqual(post(install=self.OTHER)[0], 201)
        # without a number the address is
        self.assertEqual(post("198.51.100.7")[0], 201)
        self.assertEqual(post("198.51.100.7")[0], 200)
        self.assertEqual(post("198.51.100.8")[0], 201)
        self.assertEqual(post(install=self.ONE, text=body["text"] + " Again.")[0], 201)
        self.assertEqual(self.store.feedback_count(), 5)
        today = self.today()
        self.assertEqual((today["feedback:accepted"], today["feedback:duplicate"], today["feedback-senders"]),
                         (5, 4, 4))
        # a day on it is a new message
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("UPDATE feedback SET received = received - ?", (app.FEEDBACK_SAME_HOURS * 3600 + 5,))
        finally:
            db.close()
        self.assertEqual(post(install=self.ONE)[0], 201)
        self.assertEqual(post("198.51.100.7")[0], 201)

    def test_the_same_message_is_known_across_midnight_by_yesterdays_token(self):
        # an address has another token each UTC day: a quarter of an hour before midnight, and one after
        late = (self.now // 86400) * 86400 - 900
        message = app.validate_feedback(self.message())
        self.assertIs(self.store.add_feedback(message, late, self.store.tokens("198.51.100.7", late), None,
                                              lambda: True), True)
        after = self.store.tokens("198.51.100.7", late + 1800)
        self.assertEqual(len(set(after)), 2)
        self.assertIs(self.store.add_feedback(message, late + 1800, after, None, lambda: True), False)
        self.assertIs(self.store.add_feedback(message, late + 1800, self.store.tokens("198.51.100.8", late + 1800),
                                              None, lambda: True), True)
        # ...and where there is no room, a new message is not kept
        self.assertIsNone(self.store.add_feedback(app.validate_feedback(self.message()), late + 1800, after, None,
                                                  lambda: False))
        self.assertEqual(self.store.feedback_count(), 2)

    def test_a_message_that_does_not_fit_the_format_is_turned_down(self):
        self.feedback_limiter.per_hour = 1
        bad = [
            self.message(text=""),
            self.message(text="   "),                                  # only spaces
            self.message(text=" \n\t \r\n"),
            self.message(text="x" * (app.FEEDBACK_TEXT_MAX + 1)),
            self.message(text="The bell \x07 rings"),                  # a control character
            self.message(text="nothing\x00after"),
            self.message(text="\x1b[2Jgone"),
            self.message(text="a\x7fb"),
            self.message(text=None),
            self.message(text=["No list."]),
            self.message(name="x" * (app.FEEDBACK_NAME_MAX + 1)),
            self.message(name="Rock\nhound"),                          # a name is one line
            self.message(name="Rock\x07hound"),
            self.message(name=7),
            self.message(version=None),
            self.message(version="latest"),
            self.message(version="3.0.4\n"),
            self.message(version="3.0.4.1.2"),
            self.message(game=-1),
            self.message(game=1000000),
            self.message(game=41003.5),
            self.message(game="41003"),
            self.message(game=True),
            self.message(channel="x" * (app.FEEDBACK_CHANNEL_MAX + 1)),
            self.message(channel="LIVE\nPTU"),
            self.message(os="macos"),
            self.message(os="Windows"),
            ["No list."],
            "No list.",
        ]
        for body in bad:
            code, answer = self.call("/v1/feedback", body, install=self.ONE)
            self.assertEqual(code, 400, json.dumps(body)[:200])
            self.assertFalse(answer["ok"])
        raw = [b"{not json", b"", b"[" * 16000,
               b'{"text": "No list.", "version": "3.0.4", "game": ' + b"1" * 5000 + b"}",    # too long to read
               b'{"text": "No list. \xff", "version": "3.0.4"}',                            # not UTF-8
               b'{"text": "No list. \\ud83d", "version": "3.0.4"}']                         # half an emoji
        for body in raw:
            self.assertEqual(self.call("/v1/feedback", raw=body, install=self.ONE)[0], 400, body[:60])
        self.assertEqual(self.store.feedback_count(), 0)
        today = self.today()
        self.assertEqual(today["feedback:rejected"], len(bad) + len(raw))
        self.assertEqual([today["feedback:rejected:" + field] for field in
                          ("text", "name", "version", "game", "channel", "os", "message", "json")],
                         [11, 4, 4, 5, 2, 2, 2, 5])
        self.assertNotIn("rejected", today)
        # the edges fit: 4000 characters, a name of 40
        self.assertEqual(self.send_feedback(text="x" * app.FEEDBACK_TEXT_MAX, name="y" * app.FEEDBACK_NAME_MAX,
                                            channel="z" * app.FEEDBACK_CHANNEL_MAX, game=999999,
                                            install=self.ONE)[0], 201)
        # ...as the first this hour: what was turned down did not count against the limit
        self.assertEqual(self.send_feedback(install=self.ONE)[0], 429)

    def test_feedback_of_the_wrong_kind_too_large_or_without_a_length(self):
        self.assertEqual(self.call("/v1/feedback", self.message(), kind="text/plain")[0], 415)
        self.assertEqual(self.call("/v1/feedback", raw=b"x" * (app.MAX_FEEDBACK_BODY + 1))[0], 413)
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=10)
        try:
            connection.putrequest("POST", app.PREFIX + "/v1/feedback")
            connection.putheader("Content-Type", "application/json")
            connection.endheaders()
            self.assertEqual(connection.getresponse().status, 411)
        finally:
            connection.close()
        self.assertEqual(self.store.feedback_count(), 0)
        # the largest message there is fits: 4000 characters of four bytes each, the name's 40 and the channel's 20
        body = self.message(text="\U0001f44d" * app.FEEDBACK_TEXT_MAX, name="\U0001f680" * app.FEEDBACK_NAME_MAX,
                            channel="\U0001f680" * app.FEEDBACK_CHANNEL_MAX, game=999999)
        raw = json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.assertTrue(16000 < len(raw) <= app.MAX_FEEDBACK_BODY, len(raw))
        self.assertEqual(self.call("/v1/feedback", raw=raw)[0], 201)
        self.assertEqual(self.feedback_rows()[0]["text"], body["text"])

    def test_feedback_has_limits_of_its_own(self):
        self.assertEqual((app.FEEDBACK_PER_HOUR, app.FEEDBACK_PER_DAY, app.FEEDBACK_PER_DAY_ALL), (5, 20, 500))
        self.feedback_limiter.per_hour = app.FEEDBACK_PER_HOUR
        kept = self.message()
        self.assertEqual(self.call("/v1/feedback", kept, address="192.0.2.1")[0], 201)
        for _ in range(app.FEEDBACK_PER_HOUR - 1):
            self.assertEqual(self.send_feedback(address="192.0.2.1")[0], 201)
        self.assertEqual(self.send_feedback(address="192.0.2.1"),
                         (429, {"ok": False, "error": "too many messages, try again later"}))
        self.assertEqual(self.store.feedback_count(), app.FEEDBACK_PER_HOUR)       # nothing of it kept
        self.assertEqual(self.send_feedback(address="192.0.2.2")[0], 201)
        # one kept already, or one that does not fit the format, is answered as ever
        self.assertEqual(self.call("/v1/feedback", kept, address="192.0.2.1")[0], 200)
        self.assertEqual(self.send_feedback(address="192.0.2.1", text="")[0], 400)
        # the readings' and the rocks' limits are others
        self.assertEqual(self.send(address="192.0.2.1")[0], 201)
        self.assertEqual(self.send_rocks([self.rock()], address="192.0.2.1")[0], 201)
        today = self.today()
        self.assertEqual(today["feedback:limited"], 1)
        self.assertNotIn("limited", today)
        self.assertNotIn("rocks:limited", today)
        self.assertTrue(all(len(k) == 32 for k in self.feedback_limiter.seen))

    def test_feedback_is_limited_by_the_day_and_for_everyone_together(self):
        self.feedback_limiter.per_day = 3
        for _ in range(3):
            self.assertEqual(self.send_feedback(address="192.0.2.1")[0], 201)
        self.assertEqual(self.send_feedback(address="192.0.2.1")[0], 429)
        self.feedback_limiter.overall = 5
        self.assertEqual(self.send_feedback(address="192.0.2.2")[0], 201)
        self.assertEqual(self.send_feedback(address="192.0.2.3")[0], 201)
        self.assertEqual(self.send_feedback(address="192.0.2.4")[0], 429)       # five from everyone
        self.assertEqual(self.store.feedback_count(), 5)
        self.assertEqual(self.today()["feedback:limited"], 2)
        # ...and as time goes: two an hour, three a day, four from everyone
        limiter = app.FeedbackLimiter(per_hour=2, per_day=3, overall=4)
        self.assertTrue(limiter.allow("192.0.2.1", 1000))
        self.assertTrue(limiter.allow("192.0.2.1", 1001))
        self.assertFalse(limiter.allow("192.0.2.1", 1002))
        self.assertTrue(limiter.allow("192.0.2.1", 4601))        # an hour on, the hour's two are let go
        self.assertFalse(limiter.allow("192.0.2.1", 8300))       # ...the day's three not yet
        self.assertTrue(limiter.allow("192.0.2.2", 8300))
        self.assertFalse(limiter.allow("192.0.2.3", 8301))       # everyone's four
        self.assertEqual(len(limiter.seen), 2)                   # one turned away leaves nothing behind
        self.assertTrue(limiter.allow("192.0.2.1", 87401))       # a day after its first two
        self.assertTrue(limiter.allow("192.0.2.3", 87402))

    def test_health_counts_the_feedback(self):
        self.send_feedback()
        self.send_feedback(address="198.51.100.9")
        self.send_feedback(text="")
        code, answer = self.call("/v1/health")
        self.assertEqual((code, answer["observations"], answer["rocks"], answer["feedback"]), (200, 0, 0, 2))

    def test_the_feedback_is_for_the_operator_alone(self):
        first = self.message(text="No list on the MOLE.\n\"Pilot seat\", 4.10.3; l\u00e4uft nicht \U0001f44d",
                             name="Rockhound, Jr.")
        second = {"text": "=1+1", "version": "3.0.3"}
        self.assertEqual(self.call("/v1/feedback", first, install=self.ONE)[0], 201)
        self.assertEqual(self.call("/v1/feedback", second, address="198.51.100.7")[0], 201)
        self.assertEqual(self.get("/v1/feedback/export.csv", "198.51.100.7"),
                         (404, {"ok": False, "error": "not found"}))
        self.assertEqual(self.call("/v1/feedback")[0], 404)       # sent, not asked for
        code, text = self.call("/v1/feedback/export.csv")
        self.assertEqual(code, 200)
        kept = self.feedback_rows()
        # the newest first, each as it was sent
        self.assertEqual(list(csv.reader(io.StringIO(text))), [
            ["id", "received", "install", "name", "text", "version", "game", "channel", "os", "debug_size"],
            ["2", app.utc_iso(kept[1]["received"]), "", "", "=1+1", "3.0.3", "", "", "", ""],
            ["1", app.utc_iso(kept[0]["received"]), self.ONE, "Rockhound, Jr.", first["text"], "3.0.4", "41003",
             "LIVE", "windows", ""]])
        self.assertNotIn(kept[0]["source"], text)                   # never the token
        self.assertEqual(self.today()["req:feedback-export"], 1)    # the one through nginx
        # ...and the same from the command line
        target = os.path.join(self.folder.name, "feedback.csv")
        out = io.StringIO()
        app.DB_PATH, was = self.store.path, app.DB_PATH
        try:
            with contextlib.redirect_stdout(out):
                app.main(["--feedback-export", target])
        finally:
            app.DB_PATH = was
        self.assertIn("2 messages written to", out.getvalue())
        with open(target, encoding="utf-8", newline="") as f:
            self.assertEqual(f.read(), text)

    def test_the_admin_view_gets_the_newest_messages_and_how_many_came_in_by_day(self):
        self.assertEqual(self.get("/v1/stats")[1]["feedback"],
                         {"messages": [], "came_in": {}, "totals": {"messages": 0}})
        first = self.message(text="No list on the MOLE.\nL\u00e4uft nicht \U0001f44d")
        self.assertEqual(self.call("/v1/feedback", first, install=self.ONE)[0], 201)
        self.assertEqual(self.call("/v1/feedback", {"text": "Thanks.", "version": "3.0.3"}, address="198.51.100.7")[0],
                         201)
        self.assertEqual(self.get("/v1/stats", "198.51.100.7")[0], 404)     # through nginx it is not there
        code, stats = self.get("/v1/stats?days=7")
        kept = self.feedback_rows()
        day = app.utc_day(time.time())
        self.assertEqual((code, stats["feedback"]), (200, {
            "messages": [
                {"id": 2, "received": kept[1]["received"], "install": None, "name": None, "text": "Thanks.",
                 "version": "3.0.3", "game": None, "channel": None, "os": None, "debug_size": None},
                {"id": 1, "received": kept[0]["received"], "install": self.ONE, "name": "Rockhound",
                 "text": first["text"], "version": "3.0.4", "game": 41003, "channel": "LIVE", "os": "windows",
                 "debug_size": None}],
            "came_in": {day: {"messages": 2}}, "totals": {"messages": 2}}))
        self.assertNotIn(kept[0]["source"], json.dumps(stats))      # never the token
        self.assertEqual(stats["counters"][day]["feedback:accepted"], 2)
        # a message from before the days asked for is listed, and counted with all of them only
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("UPDATE feedback SET received = received - 8 * 86400 WHERE id = 1")
        finally:
            db.close()
        feedback = self.get("/v1/stats?days=7")[1]["feedback"]
        self.assertEqual((len(feedback["messages"]), feedback["came_in"], feedback["totals"]),
                         (2, {day: {"messages": 1}}, {"messages": 2}))
        # ...and no more than the newest so many are listed
        was = app.FEEDBACK_STATS_NEWEST
        app.FEEDBACK_STATS_NEWEST = 1
        try:
            feedback = self.get("/v1/stats")[1]["feedback"]
        finally:
            app.FEEDBACK_STATS_NEWEST = was
        self.assertEqual(([m["text"] for m in feedback["messages"]], feedback["totals"]),
                         (["Thanks."], {"messages": 2}))

    def test_a_message_keeps_no_address_and_loses_the_senders_token_after_two_days(self):
        self.send_feedback(address="198.51.100.7", install=self.ONE)
        self.send(address="198.51.100.7")
        self.assertEqual(self.feedback_rows()[0]["source"], self.rows()[0]["source"])    # a reading's token
        self.store.prune(self.now + 3600)
        self.assertIsNotNone(self.feedback_rows()[0]["source"])
        self.store.prune(self.now + 49 * 3600)
        row = self.feedback_rows()[0]
        self.assertIsNone(row["source"])
        # the message stays, with the number and the name it came with
        self.assertEqual((self.store.feedback_count(), row["install"], row["name"]), (1, self.ONE, "Rockhound"))
        kept = b""
        for path in (self.store.path, self.store.path + "-wal"):
            if os.path.exists(path):
                with open(path, "rb") as f:
                    kept += f.read()
        self.assertNotIn(b"198.51.100", kept)

    def test_feedback_and_readings_do_not_hold_each_other_back(self):
        # an install held back for what it sent as rocks can still write
        for _ in range(app.MISFITS_PER_HOUR):
            self.assertEqual(self.send_rocks([self.rock()], install=self.ONE, v=2)[0], 400)
        self.assertEqual(self.send_rocks([self.rock()], install=self.ONE)[0], 429)
        self.assertEqual(self.send_feedback(install=self.ONE)[0], 201)
        # ...and messages turned down hold back neither its rocks nor its readings
        for _ in range(app.MISFITS_PER_HOUR + 1):
            self.assertEqual(self.send_feedback(address="198.51.100.9", install=self.OTHER, text="")[0], 400)
        self.assertEqual(self.send_rocks([self.rock()], address="198.51.100.9", install=self.OTHER)[0], 201)
        self.assertEqual(self.send(address="198.51.100.9", install=self.OTHER)[0], 201)
        today = self.today()
        self.assertEqual((today["rocks:held"], today["feedback:rejected"], today["feedback:accepted"]),
                         (1, app.MISFITS_PER_HOUR + 1, 1))
        self.assertNotIn("held", today)

    def test_a_database_from_before_the_feedback_gets_its_table(self):
        self.send()
        self.send_rocks([self.rock()])
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("DROP TABLE feedback")
        finally:
            db.close()
        app.Store(self.store.path)
        self.assertEqual(self.send_feedback()[0], 201)
        self.assertEqual((self.store.count(), self.store.rock_count(), self.store.feedback_count()), (1, 1, 1))

    # ---------------------------------------------------------------- a bug report's debug folder

    def zipped(self, files=None):
        # a debug folder as Bedrock zips it: logs, and a picture, which does not pack
        files = files or {"debug/session.txt": b"Bedrock 3.0.4\r\n", "debug/scan_log.csv": b"12:00:01,MOLE\r\n" * 200,
                          "debug/snapshot_1.png": os.urandom(3000)}
        out = io.BytesIO()
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            for name, data in files.items():
                z.writestr(name, data)
        return out.getvalue()

    def ticket(self, data, address="203.0.113.1", install=None):
        # a bug report that says its zip follows: the message's number and the token the answer gave
        code, answer = self.call("/v1/feedback", self.message(debug=len(data)), address=address, install=install)
        self.assertEqual((code, sorted(answer)), (201, ["id", "ok", "stored", "upload"]))
        return answer["id"], answer["upload"]

    def upload(self, number, token, data=None, kind="application/zip", address="203.0.113.1", length=None):
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=10)
        try:
            connection.putrequest("POST", "%s/v1/feedback/%s/debug" % (app.PREFIX, number))
            connection.putheader("Content-Type", kind)
            connection.putheader("X-Real-IP", address)
            if token:
                connection.putheader("X-Bedrock-Upload", token)
            if data is not None or length is not None:
                connection.putheader("Content-Length", str(len(data) if length is None else length))
            connection.endheaders(data)
            answer = connection.getresponse()
            return answer.status, json.loads(answer.read().decode("utf-8"))
        finally:
            connection.close()

    def zips(self):
        folder = os.path.join(self.folder.name, "feedback")
        return sorted(os.listdir(folder)) if os.path.isdir(folder) else []

    def test_a_bug_reports_debug_folder_comes_in_as_a_zip(self):
        data = self.zipped()
        code, answer = self.call("/v1/feedback", self.message(debug=len(data)), install=self.ONE)
        self.assertEqual((code, sorted(answer), answer["ok"], answer["stored"], answer["id"]),
                         (201, ["id", "ok", "stored", "upload"], True, True, 1))
        self.assertRegex(answer["upload"], r"^[0-9a-f]{32}\Z")
        # only the token's sha256 is kept, and for an hour
        row = self.feedback_rows()[0]
        self.assertEqual(row["upload_hash"], hashlib.sha256(answer["upload"].encode()).hexdigest())
        self.assertTrue(self.now + 3600 <= row["upload_until"] <= time.time() + 3601)
        self.assertEqual((row["debug_size"], row["debug_sha256"], row["debug_received"]), (None, None, None))
        files = b""
        for path in (self.store.path, self.store.path + "-wal"):
            if os.path.exists(path):
                with open(path, "rb") as f:
                    files += f.read()
        self.assertNotIn(answer["upload"].encode(), files)
        self.assertEqual(self.zips(), [])
        self.assertEqual(self.upload(1, answer["upload"], data), (201, {"ok": True, "stored": True}))
        # byte for byte, beside the database
        self.assertEqual(self.zips(), ["1.zip"])
        kept = os.path.join(self.folder.name, "feedback", "1.zip")
        with open(kept, "rb") as f:
            self.assertEqual(f.read(), data)
        if os.name == "posix":
            self.assertEqual(stat.S_IMODE(os.stat(kept).st_mode), 0o600)
        row = self.feedback_rows()[0]
        self.assertEqual((row["debug_size"], row["debug_sha256"], row["upload_hash"], row["upload_until"]),
                         (len(data), hashlib.sha256(data).hexdigest(), None, None))
        self.assertTrue(self.now <= row["debug_received"] <= time.time() + 1)
        today = self.today()
        self.assertEqual((today["req:feedback"], today["req:feedback-debug"], today["debug:offered"],
                          today["debug:accepted"]), (1, 1, 1, 1))
        # a message that says nothing of a zip is answered as ever
        self.assertEqual(self.send_feedback(), (201, {"ok": True, "stored": True}))
        self.assertEqual(self.send_feedback(debug=0), (201, {"ok": True, "stored": True}))
        self.assertEqual(self.send_feedback(debug=None), (201, {"ok": True, "stored": True}))
        # ...and whoever runs the service copies the zip out
        target = os.path.join(self.folder.name, "out.zip")
        out = io.StringIO()
        app.DB_PATH, was = self.store.path, app.DB_PATH
        try:
            with contextlib.redirect_stdout(out):
                self.assertEqual(app.main(["--feedback-debug", "1", target]), 0)
                self.assertEqual(app.main(["--feedback-debug", "2", target + ".none"]), 1)
        finally:
            app.DB_PATH = was
        self.assertIn("%d bytes written to" % len(data), out.getvalue())
        self.assertIn("message 2 has no debug folder", out.getvalue())
        with open(target, "rb") as f:
            self.assertEqual(f.read(), data)
        self.assertFalse(os.path.exists(target + ".none"))

    def fetch(self, path, address=None, method="GET"):
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=10)
        try:
            connection.putrequest(method, app.PREFIX + path)
            if address:
                connection.putheader("X-Real-IP", address)
            connection.endheaders()
            answer = connection.getresponse()
            return answer.status, dict(answer.getheaders()), answer.read()
        finally:
            connection.close()

    def test_the_operator_gets_a_zip_back_from_inside_only(self):
        data = self.zipped()
        number, token = self.ticket(data)
        self.assertEqual(self.upload(number, token, data), (201, {"ok": True, "stored": True}))
        path = "/v1/feedback/%d/debug.zip" % number
        code, headers, body = self.fetch(path)
        self.assertEqual((code, headers["Content-Type"], int(headers["Content-Length"]), body),
                         (200, "application/zip", len(data), data))
        self.assertEqual(headers["Content-Disposition"], 'attachment; filename="bedrock-feedback-%d.zip"' % number)
        self.assertEqual(headers["Cache-Control"], "no-store")
        code, headers, body = self.fetch(path, method="HEAD")
        self.assertEqual((code, int(headers["Content-Length"]), body), (200, len(data), b""))
        # through nginx it is not there, and that is all it says
        code, _, body = self.fetch(path, address="203.0.113.9")
        self.assertEqual((code, json.loads(body)), (404, {"ok": False, "error": "not found"}))
        self.assertEqual(self.today()["req:feedback-debug-zip"], 1)
        # a message without one, and no message
        code, answer = self.send_feedback(address="203.0.113.5")
        self.assertEqual(code, 201)
        none = (404, {"ok": False, "error": "no debug folder"})
        for other in (number + 1, 99):
            code, _, body = self.fetch("/v1/feedback/%d/debug.zip" % other)
            self.assertEqual((code, json.loads(body)), none)
        for wrong in ("/v1/feedback/0/debug.zip", "/v1/feedback/x/debug.zip", "/v1/feedback/1/debug.zip/"):
            code, _, body = self.fetch(wrong)
            self.assertEqual((code, json.loads(body)), (404, {"ok": False, "error": "not found"}))
        # gone with its 90 days, it is not handed out either
        self.store.prune(int(time.time()) + app.FEEDBACK_DEBUG_DAYS * 86400 + 1)
        code, _, body = self.fetch(path)
        self.assertEqual((code, json.loads(body)), none)

    def test_a_zip_comes_in_with_the_token_its_message_was_answered_with(self):
        data = self.zipped()
        number, token = self.ticket(data)
        other, others = self.ticket(data)
        wrong = (403, {"ok": False, "error": "the token does not fit, was used or holds no longer"})
        self.assertEqual(self.upload(number, "0" * 32, data), wrong)
        self.assertEqual(self.upload(number, None, data), wrong)
        self.assertEqual(self.upload(number, "not a token", data), wrong)
        self.assertEqual(self.upload(number, others, data), wrong)                  # another message's
        self.assertEqual(self.upload(99, token, data), (404, {"ok": False, "error": "no such message"}))
        # it holds for an hour
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("UPDATE feedback SET upload_until = ? WHERE id = ?", (int(time.time()) - 1, other))
        finally:
            db.close()
        self.assertEqual(self.upload(other, others, data), wrong)
        # ...and for one try: a zip turned down has used it up
        self.assertEqual(self.upload(number, token, b"PK\x03\x04 and no zip after it")[0], 400)
        self.assertEqual(self.upload(number, token, data), wrong)
        self.assertEqual((self.zips(), self.call("/v1/health")[1]["feedback_debug"]), ([], 0))
        self.assertEqual(self.today()["debug:denied"], 7)
        # none of it counts against the address, as readings that do not fit would
        for _ in range(app.MISFITS_PER_HOUR + 1):
            self.assertEqual(self.upload(number, "f" * 32, data, address="198.51.100.9")[0], 403)
        self.assertEqual(self.send(address="198.51.100.9")[0], 201)
        self.assertEqual(self.send_rocks([self.rock()], address="198.51.100.9")[0], 201)

    def test_a_zip_too_large_is_turned_down_before_it_is_read(self):
        data = self.zipped()
        number, token = self.ticket(data)
        # by the length it says: nothing of it was sent, and the answer came
        self.assertEqual(self.upload(number, token, length=app.FEEDBACK_DEBUG_MAX + 1),
                         (413, {"ok": False, "error": "too large"}))
        self.assertEqual(self.upload(number, token)[0], 411)
        self.assertEqual(self.upload(number, token, data, kind="application/json"),
                         (415, {"ok": False, "error": "send application/zip"}))
        was = app.FEEDBACK_DEBUG_MAX
        try:
            app.FEEDBACK_DEBUG_MAX = len(data) - 1
            self.assertEqual(self.upload(number, token, length=len(data))[0], 413)
            # ...and none of them used the token up: at the most a zip may be, it is kept
            app.FEEDBACK_DEBUG_MAX = len(data)
            self.assertEqual(self.upload(number, token, data)[0], 201)
        finally:
            app.FEEDBACK_DEBUG_MAX = was
        self.assertEqual(self.zips(), ["1.zip"])

    def test_what_is_no_debug_folder_is_turned_down(self):
        good = self.zipped()
        body = self.message(debug=len(good))

        def sent(data):
            # the same report again: each try needs a token of its own
            answer = self.call("/v1/feedback", body)[1]
            return self.upload(answer["id"], answer["upload"], data)

        def named(name):
            # a zip with a file of that name, written as it is - a Windows zip may use backslashes
            mark = "debug/" + "x" * (len(name) - 6)
            return self.zipped({"debug/session.txt": b"ok", mark: b"x"}).replace(mark.encode(), name.encode())

        directory = good.index(b"PK\x01\x02")
        bad = {
            "zip": [b"", b"not a zip at all", b"\x89PNG\r\n\x1a\n" + os.urandom(500),
                    b"PK\x05\x06" + b"\x00" * 18,                                    # an empty zip
                    b"MZ" + good,                                                   # something before it
                    good[:len(good) // 2],                                          # half of one
                    good[:directory] + b"\x00" * (len(good) - directory)],          # no directory at its end
            "name": [named("../outside.txt"), named("debug/../../outside.txt"), named("debug\\..\\outside.txt"),
                     named("/etc/cron.d/outside"), named("\\\\server\\share\\outside"),
                     named("C:/Windows/outside.dll"), named("c:\\Windows\\outside.dll"), named("C:outside.dll")],
            # its directory says two gigabytes, which nobody unpacks to see
            "size": [good[:directory + 24] + (0x7FFFFFFF).to_bytes(4, "little") + good[directory + 28:]],
        }
        for why, zips in bad.items():
            for data in zips:
                code, answer = sent(data)
                self.assertEqual((code, answer["ok"]), (400, False), (why, data[:40]))
        # ...nor one with more files than a debug folder has
        was = app.FEEDBACK_DEBUG_ENTRIES
        try:
            app.FEEDBACK_DEBUG_ENTRIES = 3
            self.assertEqual(sent(self.zipped({"debug/%d.txt" % i: b"x" for i in range(4)}))[0], 400)
            self.assertEqual(sent(b"PK\x03\x04" + b"PK\x01\x02" * 31)[0], 400)      # not even read as a zip
            self.assertEqual(sent(self.zipped({"debug/%d.txt" % i: b"x" for i in range(3)}))[0], 201)
        finally:
            app.FEEDBACK_DEBUG_ENTRIES = was
        today = self.today()
        self.assertEqual([today["debug:rejected:" + why] for why in ("zip", "name", "size", "entries")],
                         [len(bad["zip"]), len(bad["name"]), 1, 2])
        self.assertEqual(today["debug:rejected"], len(bad["zip"]) + len(bad["name"]) + 3)
        # only the last was kept, and nothing of the others is left
        self.assertEqual((self.zips(), self.store.feedback_count()), (["1.zip"], 1))

    def test_an_address_sends_three_zips_a_day(self):
        self.assertEqual((app.FEEDBACK_DEBUG_MAX, app.FEEDBACK_DEBUG_PER_DAY, app.FEEDBACK_DEBUG_TOTAL,
                          app.FEEDBACK_DEBUG_DAYS, app.FEEDBACK_UPLOAD_MINUTES),
                         (32 * 1024 * 1024, 3, 2 * 1024 ** 3, 90, 60))
        limit = app.debug_limit()
        self.assertEqual((limit.per_hour, limit.per_day), (3, 3))
        self.debug_limiter.per_hour = self.debug_limiter.per_day = app.FEEDBACK_DEBUG_PER_DAY
        data = self.zipped()
        for _ in range(app.FEEDBACK_DEBUG_PER_DAY):
            number, token = self.ticket(data, address="192.0.2.1")
            self.assertEqual(self.upload(number, token, data, address="192.0.2.1")[0], 201)
        # the fourth report is kept, its zip is not taken - nor when it asks again
        body = self.message(debug=len(data))
        self.assertEqual(self.call("/v1/feedback", body, address="192.0.2.1"),
                         (201, {"ok": True, "stored": True, "debug": "refused"}))
        self.assertEqual(self.call("/v1/feedback", body, address="192.0.2.1"),
                         (200, {"ok": True, "stored": False, "debug": "refused"}))
        self.assertEqual(self.ticket(data, address="192.0.2.2")[0], 5)
        self.assertEqual((self.store.feedback_count(), self.store.debug_count()), (5, 3))
        today = self.today()
        self.assertEqual((today["debug:offered"], today["debug:refused"]), (4, 2))
        self.assertTrue(all(len(k) == 32 for k in self.debug_limiter.seen))         # no address in it

    def test_the_zips_kept_have_a_limit_together(self):
        data = self.zipped()
        was = app.FEEDBACK_DEBUG_TOTAL
        try:
            app.FEEDBACK_DEBUG_TOTAL = 2 * len(data) + 10
            first, second, third = self.ticket(data), self.ticket(data), self.ticket(data)
            self.assertEqual(self.upload(*first, data)[0], 201)
            self.assertEqual(self.upload(*second, data)[0], 201)
            # no room for a third: it is not kept, and no other is asked for
            self.assertEqual(self.upload(*third, data), (507, {"ok": False, "error": "no room for it"}))
            self.assertEqual(self.call("/v1/feedback", self.message(debug=len(data))),
                             (201, {"ok": True, "stored": True, "debug": "refused"}))
            self.assertEqual(self.zips(), ["1.zip", "2.zip"])
            # ...with room again, the token still holds
            app.FEEDBACK_DEBUG_TOTAL = 3 * len(data)
            self.assertEqual(self.upload(*third, data)[0], 201)
        finally:
            app.FEEDBACK_DEBUG_TOTAL = was
        self.assertEqual((self.store.debug_count(), self.today()["debug:full"]), (3, 1))

    def test_a_zip_that_may_not_come_is_refused_and_its_message_kept(self):
        self.assertEqual(self.call("/v1/feedback", self.message(debug=app.FEEDBACK_DEBUG_MAX + 1)),
                         (201, {"ok": True, "stored": True, "debug": "refused"}))
        self.assertIsNone(self.feedback_rows()[0]["upload_hash"])
        self.assertIn("upload", self.call("/v1/feedback", self.message(debug=app.FEEDBACK_DEBUG_MAX))[1])
        # what is no size is a message that does not fit the format
        for size in (-1, 1.5, "4096", True, [4096], 2 ** 60):
            self.assertEqual(self.send_feedback(debug=size)[0], 400, size)
        self.assertEqual((self.store.feedback_count(), self.today()["feedback:rejected:debug"]), (2, 6))

    def test_the_same_report_again_gets_another_token_until_its_zip_is_kept(self):
        data = self.zipped()
        body = self.message(debug=len(data))
        first = self.call("/v1/feedback", body, install=self.ONE)[1]
        code, again = self.call("/v1/feedback", body, install=self.ONE)
        self.assertEqual((code, sorted(again), again["stored"], again["id"]),
                         (200, ["id", "ok", "stored", "upload"], False, first["id"]))
        self.assertNotEqual(again["upload"], first["upload"])
        # the token given before holds no longer
        self.assertEqual(self.upload(first["id"], first["upload"], data)[0], 403)
        self.assertEqual(self.upload(first["id"], again["upload"], data)[0], 201)
        # with its zip kept, the message takes no other
        self.assertEqual(self.call("/v1/feedback", body, install=self.ONE),
                         (200, {"ok": True, "stored": False, "debug": "stored"}))
        self.assertEqual(self.upload(first["id"], again["upload"], data),
                         (409, {"ok": False, "error": "it has its debug folder already"}))
        # ...and one sent without, then again as a bug report, gets its zip after all
        plain = self.message()
        self.assertEqual(self.call("/v1/feedback", plain), (201, {"ok": True, "stored": True}))
        code, answer = self.call("/v1/feedback", dict(plain, debug=len(data)))
        self.assertEqual((code, answer["stored"], answer["id"]), (200, False, 2))
        self.assertEqual(self.upload(2, answer["upload"], data)[0], 201)
        self.assertEqual((self.store.feedback_count(), self.zips()), (2, ["1.zip", "2.zip"]))
        today = self.today()
        self.assertEqual((today["debug:offered"], today["debug:stored"], today["debug:accepted"]), (3, 1, 2))

    def test_a_zip_goes_after_ninety_days_and_its_message_stays(self):
        data = self.zipped()
        number, token = self.ticket(data, install=self.ONE)
        self.assertEqual(self.upload(number, token, data)[0], 201)
        self.ticket(data)                                    # a token that is never used
        left = os.path.join(self.folder.name, "feedback", "upload-left.part")
        with open(left, "wb") as f:                          # what a zip left on its way in, the service stopped
            f.write(data[:100])
        self.store.prune(self.now + 1800)
        self.assertEqual(self.zips(), ["1.zip", "upload-left.part"])
        self.assertIsNotNone(self.feedback_rows()[1]["upload_hash"])
        # an hour on, the token holds no more and what was left is cleared away
        self.store.prune(self.now + 2 * 3600)
        self.assertEqual(self.zips(), ["1.zip"])
        row = self.feedback_rows()[1]
        self.assertEqual((row["upload_hash"], row["upload_until"]), (None, None))
        self.store.prune(self.now + (app.FEEDBACK_DEBUG_DAYS - 1) * 86400)
        self.assertEqual((self.zips(), self.store.debug_count()), (["1.zip"], 1))
        self.store.prune(self.now + (app.FEEDBACK_DEBUG_DAYS + 1) * 86400)
        self.assertEqual((self.zips(), self.store.debug_count()), ([], 0))
        row = self.feedback_rows()[0]
        self.assertEqual((row["debug_size"], row["debug_sha256"], row["debug_received"]), (None, None, None))
        self.assertEqual((self.store.feedback_count(), row["install"], row["name"]), (2, self.ONE, "Rockhound"))
        self.assertEqual(self.call("/v1/health")[1]["feedback_debug"], 0)

    def test_a_feedback_table_from_before_the_debug_folders_gets_their_columns(self):
        path = os.path.join(self.folder.name, "before.db")
        db = sqlite3.connect(path)
        try:
            with db:
                db.execute("CREATE TABLE feedback (id INTEGER PRIMARY KEY, received INTEGER NOT NULL, source TEXT,"
                           " install TEXT, name TEXT, text TEXT NOT NULL, version TEXT NOT NULL, game INTEGER,"
                           " channel TEXT, os TEXT)")
                db.execute("INSERT INTO feedback (received, text, version) VALUES (?, 'From before.', '3.0.3')",
                           (self.now,))
        finally:
            db.close()
        app.Store(path)
        store = app.Store(path)                              # ...and the start after finds them there
        db = sqlite3.connect(path)
        try:
            columns = [row[1] for row in db.execute("PRAGMA table_info(feedback)")]
            indexes = {row[1] for row in db.execute("PRAGMA index_list(feedback)")}
        finally:
            db.close()
        self.assertEqual(columns[-5:], ["debug_size", "debug_sha256", "debug_received", "upload_hash", "upload_until"])
        self.assertEqual(len(columns), 15)
        self.assertTrue({"feedback_debug", "feedback_upload"} <= indexes)
        self.assertEqual((store.feedback_count(), store.debug_count()), (1, 0))
        # the message from before can get its zip
        token, why = store.debug_ticket(1, 1000, self.now, lambda: True)
        self.assertEqual((len(token), why), (32, None))
        self.assertIsNone(store.debug_claim(1, token, 1000, self.now))
        self.assertEqual(store.debug_claim(1, token, 1000, self.now), "token")

    def test_health_counts_the_zips(self):
        data = self.zipped()
        self.assertEqual(self.call("/v1/health")[1]["feedback_debug"], 0)
        number, token = self.ticket(data)
        self.ticket(data)
        self.assertEqual(self.upload(number, token, data)[0], 201)
        answer = self.call("/v1/health")[1]
        self.assertEqual((answer["feedback"], answer["feedback_debug"]), (2, 1))

    def test_the_operator_sees_which_message_brought_a_zip(self):
        data = self.zipped()
        number, token = self.ticket(data, install=self.ONE)
        self.assertEqual(self.upload(number, token, data)[0], 201)
        pending = self.ticket(data, address="198.51.100.7")[1]
        code, text = self.call("/v1/feedback/export.csv")
        rows = list(csv.reader(io.StringIO(text)))
        self.assertEqual((code, rows[0][0], rows[0][-1]), (200, "id", "debug_size"))
        self.assertEqual([(row[0], row[-1]) for row in rows[1:]], [("2", ""), ("1", str(len(data)))])
        code, stats = self.get("/v1/stats")
        self.assertEqual([(m["id"], m["debug_size"]) for m in stats["feedback"]["messages"]],
                         [(2, None), (1, len(data))])
        # neither says a token or its sha256
        for told in (text, json.dumps(stats)):
            self.assertNotIn(pending, told)
            self.assertNotIn(self.feedback_rows()[1]["upload_hash"], told)
        # ...through nginx neither is there, and no route hands out a zip
        self.assertEqual(self.get("/v1/feedback/export.csv", "198.51.100.7")[0], 404)
        self.assertEqual(self.get("/v1/stats", "198.51.100.7")[0], 404)
        self.assertEqual(self.get("/v1/feedback/1/debug")[0], 404)
        self.assertEqual(self.get("/v1/feedback/1/debug", "198.51.100.7")[0], 404)
        self.assertEqual(self.get("/v1/feedback/1.zip")[0], 404)

    # ---------------------------------------------------------------- the crew finder

    GONE = (404, {"ok": False, "error": "no such live crew", "code": "gone"})
    NOT_ITS = (403, {"ok": False, "error": "no token, or not this crew's", "code": "token"})

    def crew_body(self, **changes):
        # as Bedrock's Community page posts it
        c = {"handle": "Ravaxx", "discord": ".ravaxx", "text": "MOLE run in the Keeger Belt, need 2 turret operators.",
             "ship": "Argo MOLE", "place": "Nyx - Keeger Belt", "tz": 60, "channel": "LIVE", "version": "3.1.0"}
        c.update(changes)
        return c

    def crew_call(self, path, body=None, token=None, address="203.0.113.1", install=None, raw=None,
                  kind="application/json", headers=()):
        # as Bedrock sends it, through nginx where there is an address: the status, the answer and its bytes
        if raw is None and body is not None:
            try:
                raw = json.dumps(body, ensure_ascii=False).encode("utf-8")
            except UnicodeEncodeError:      # half an emoji is no UTF-8: escaped, as JSON may have it
                raw = json.dumps(body).encode("ascii")
        request = urllib.request.Request(self.base + path, data=raw, method="POST" if raw is not None else "GET")
        request.add_header("User-Agent", "Bedrock/3.1.0 (Windows)")
        if raw is not None:
            request.add_header("Content-Type", kind)
        for name, value in (("X-Real-IP", address), ("X-Bedrock-Install", install), ("X-Bedrock-Crew", token)) + tuple(
                headers):
            if value:
                request.add_header(name, value)
        try:
            with urllib.request.urlopen(request, timeout=10) as answer:
                status, text = answer.status, answer.read()
        except urllib.error.HTTPError as e:
            status, text = e.code, e.read()
        return status, json.loads(text.decode("utf-8")), text

    def post_crew(self, address="203.0.113.1", install=None, **changes):
        return self.crew_call("/v1/crews", self.crew_body(**changes), address=address, install=install)[:2]

    def crew_do(self, number, what, token=None, address="203.0.113.1", install=None):
        return self.crew_call("/v1/crews/%s/%s" % (number, what), {}, token, address, install)[:2]

    def listed(self):
        return [c["id"] for c in self.crew_call("/v1/crews")[1]["crews"]]

    def crew_rows(self):
        db = sqlite3.connect(self.store.path)
        db.row_factory = sqlite3.Row
        try:
            return {row["id"]: row for row in db.execute("SELECT * FROM crews ORDER BY rowid")}
        finally:
            db.close()

    def crew_set(self, number, **columns):
        # as if time had gone by: a crew's times moved back
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("UPDATE crews SET %s WHERE id = ?" % ", ".join("%s = ?" % name for name in columns),
                           list(columns.values()) + [number])
        finally:
            db.close()

    def kept_bytes(self):
        kept = b""
        for path in (self.store.path, self.store.path + "-wal"):
            if os.path.exists(path):
                with open(path, "rb") as f:
                    kept += f.read()
        return kept

    def test_a_crew_is_posted_and_listed_as_it_was_sent(self):
        # an en dash and an emoji, as UTF-8 the way Bedrock sends them; trimmed, and the Discord name lowercase
        text = "MOLE run in the Keeger Belt \u2013 need 2 turret operators \U0001f44d"
        status, answer, _ = self.crew_call("/v1/crews", self.crew_body(text="  " + text + " ", discord=".Ravaxx"),
                                           install=self.ONE)
        self.assertEqual((status, sorted(answer), answer["ok"]), (201, ["ends", "id", "ok", "token"], True))
        self.assertRegex(answer["id"], r"^[0-9a-f]{16}\Z")
        self.assertRegex(answer["token"], r"^[0-9a-f]{32}\Z")
        row = self.crew_rows()[answer["id"]]
        self.assertTrue(self.now <= row["posted"] <= time.time() + 1)
        self.assertEqual((answer["ends"], row["alive"], row["ends"]),
                         (row["posted"] + app.CREW_ALIVE_GRACE, row["posted"], answer["ends"]))
        status, listed, raw = self.crew_call("/v1/crews")
        self.assertEqual((status, listed["ok"], listed["crews"]), (200, True, [
            {"id": answer["id"], "handle": "Ravaxx", "discord": ".ravaxx", "text": text, "ship": "Argo MOLE",
             "place": "Nyx - Keeger Belt", "tz": 60, "channel": "LIVE", "posted": row["posted"],
             "ends": answer["ends"], "linked": False, "name": "", "voice": ""}]))
        self.assertTrue(self.now <= listed["generated"] <= time.time() + 1)
        # what is not ASCII goes out as UTF-8, not as \u escapes
        self.assertIn(text.encode("utf-8"), raw)
        self.assertNotIn(b"\\u", raw)
        # of the token only its sha256 is kept, and neither the address nor the install's number
        self.assertEqual(row["token_hash"], hashlib.sha256(answer["token"].encode()).hexdigest())
        for told in (answer["token"].encode(), b"203.0.113.1", self.ONE.encode()):
            self.assertNotIn(told, self.kept_bytes())
        today = self.today()
        self.assertEqual((today["crews:posted"], today["req:crew-post"], today["req:crews"]), (1, 1, 1))

    def test_the_newest_crews_come_first_and_no_more_than_so_many(self):
        numbers = [self.post_crew(address="198.51.100.%d" % i)[1]["id"] for i in range(3)]
        self.assertEqual(self.listed(), numbers[::-1])
        was, app.CREW_LIST_MOST = app.CREW_LIST_MOST, 2
        try:
            self.assertEqual(self.listed(), numbers[:0:-1])
        finally:
            app.CREW_LIST_MOST = was

    def test_a_crew_that_does_not_fit_is_turned_down_with_its_code(self):
        words = os.path.join(self.folder.name, "crew_words.txt")
        with open(words, "w", encoding="utf-8") as f:
            f.write("# the operator's list\nscam\n")
        bad = {
            "handle": [{"handle": "Ra"}, {"handle": "R" * 61}, {"handle": "Rav axx"}, {"handle": "Rav.axx"},
                       {"handle": "Ravaxx\n"}, {"handle": None}, {"handle": 7}],
            "discord": [{"discord": "@ravaxx"}, {"discord": "r"}, {"discord": "r" * 33}, {"discord": "rav..axx"},
                        {"discord": "rav axx"}, {"discord": "rav-axx"}, {"discord": None}],
            "text": [{"text": ""}, {"text": " \t "}, {"text": "x" * 141}, {"text": "two\nlines"}, {"text": "a\tb"},
                     {"text": "bell \x07"}, {"text": "a\u2028b"}, {"text": "half \ud83d"}, {"text": None},
                     {"text": ["x"]}],
            "link": [{"text": "see https://example"}, {"text": "WWW.example"}, {"text": "join discord.gg/abc"},
                     {"text": "discordapp.com/invite"}, {"text": "crew at rocks.io"}],
            "words": [{"text": "no SCAM here"}],
            "ship": [{"ship": "x" * 41}, {"ship": "Argo\nMOLE"}, {"ship": 7}],
            "place": [{"place": "x" * 61}, {"place": "Nyx\x00"}],
            "tz": [{"tz": -721}, {"tz": 841}, {"tz": 60.5}, {"tz": "60"}, {"tz": True}, {"tz": None}],
            "channel": [{"channel": "live"}, {"channel": "LIVE1"}, {"channel": "X" * 21}, {"channel": "LIVE PTU"},
                        {"channel": 1}],
            "version": [{"version": "latest"}, {"version": "3.1.0\n"}, {"version": "3.1.0.1.2"}, {"version": None}],
        }
        was, app.CREW_WORDS_FILE = app.CREW_WORDS_FILE, words
        try:
            for code, changes in bad.items():
                for change in changes:
                    status, answer = self.post_crew(install=self.ONE, **change)
                    self.assertEqual((status, answer["ok"], answer["code"]), (400, False, code), change)
                    self.assertIsInstance(answer["error"], str)
            self.assertEqual(self.post_crew(text="no scams here", install=self.ONE)[0], 201)   # whole words only
        finally:
            app.CREW_WORDS_FILE = was
        self.assertEqual(self.crew_call("/v1/crews", {"handle": "Ravaxx"})[1]["code"], "discord")
        for raw in (b"{not json", b"", b"[1, 2]", b'"crew"', b"[" * 4000, b'{"text": "no list \xff"}'):
            status, answer, _ = self.crew_call("/v1/crews", raw=raw, install=self.ONE)
            self.assertEqual((status, answer["code"]), (400, "json"), raw[:40])
        today = self.today()
        expected = {code: len(changes) for code, changes in bad.items()}
        expected["discord"] += 1
        expected["json"] = 6
        self.assertEqual({code: today.get("crews:rejected:" + code) for code in expected}, expected)
        self.assertEqual(today["crews:rejected"], sum(expected.values()))
        # it counts against nobody: the address has the hour's six posts still
        for _ in range(app.CREW_POSTS_PER_HOUR - 1):
            self.assertEqual(self.post_crew(install=self.ONE)[0], 201)
        self.assertEqual(self.post_crew(install=self.ONE)[1]["code"], "limited")
        self.assertNotIn("held", today)

    def test_a_crew_at_the_edges_of_its_fields_fits(self):
        edges = [{"handle": "Abc"}, {"handle": "a" * 60}, {"handle": "Rav_axx-2"}, {"discord": "ab"},
                 {"discord": "a" * 32}, {"discord": "Rav.Axx_9"}, {"text": "x" * 140}, {"text": "\U0001f680" * 140},
                 {"text": "\n  padded \t"}, {"ship": ""}, {"ship": "x" * 40}, {"place": ""}, {"place": "x" * 60},
                 {"tz": -720}, {"tz": 840}, {"tz": 0}, {"tz": 330.0}, {"channel": ""}, {"channel": "TECH-PREVIEW"},
                 {"channel": "X" * 20},
                 {"ship": None, "place": None, "channel": None},    # left out
                 {"shots": [1, 2], "v": 2}]                         # what a newer Bedrock may add
        for i, change in enumerate(edges):
            self.assertEqual(self.post_crew(address="192.0.2.%d" % i, **change)[0], 201, change)
        listed = self.crew_call("/v1/crews")[1]["crews"]
        self.assertEqual(len(listed), len(edges))
        self.assertIn("rav.axx_9", [c["discord"] for c in listed])
        self.assertEqual([(c["text"], c["tz"]) for c in listed if c["text"] == "padded" or c["tz"] == 330],
                         [("MOLE run in the Keeger Belt, need 2 turret operators.", 330), ("padded", 60)])
        self.assertEqual([(c["ship"], c["place"], c["channel"]) for c in listed if not c["ship"] and not c["place"]],
                         [("", "", "")])

    def test_links_and_the_operators_words_are_turned_down_where_the_contract_has_them(self):
        def code(text):
            try:
                app.validate_crew(self.crew_body(text=text))
                return ""
            except app.Invalid as e:
                return e.code

        links = ["https://rsi.com", "http://x", "HTTPS://X", "www.x", "WWW.rsi", "discord.gg/abc", "Discord.GG/abc",
                 "discordapp.com/x", "discord.io/x", "discord.me/x", "rsi.com", "my-org.NET", "x.org", "a.gg", "b.io",
                 "c.me", "d.tv", "e.xyz", "f.ru", "g.de", "h.co", "i.uk", "j.ly", "k.app", "l.link", "m.site",
                 "n.shop", "o.store"]
        for text in links:
            self.assertEqual(code("crew at " + text + " now"), "link", text)
        for text in ("MOLE run, 2.5 SCU each", "Nyx - Keeger Belt", "4.10.3 or 5.0", "e.g. a Prospector",
                     "No. 5 turret", "come.to the belt", "orgs welcome", "a.comet", "dot.common", "x.coms", "www"):
            self.assertEqual(code(text), "", text)
        path = os.path.join(self.folder.name, "words.txt")
        was, app.CREW_WORDS_FILE = app.CREW_WORDS_FILE, path
        try:
            self.assertEqual(code("scam"), "")                              # no file: no list
            with open(path, "w", encoding="utf-8-sig", newline="") as f:     # as Notepad writes it, with a BOM
                f.write("# blocked\r\nscam\r\n\r\ngold seller\r\nf*ck\r\n")
            for text in ("SCAM crew", "a scam.", "Gold   Seller here", "what the f*ck"):
                self.assertEqual(code(text), "words", text)
            for text in ("scams and scammers", "gold sellers", "blocked", "fck"):   # whole words, no comment
                self.assertEqual(code(text), "", text)
            # a word added holds without a restart
            with open(path, "a", encoding="utf-8") as f:
                f.write("griefer\n")
            self.assertEqual(code("no griefer please"), "words")
        finally:
            app.CREW_WORDS_FILE = was

    def test_a_crew_too_large_of_the_wrong_kind_or_without_a_length(self):
        self.assertEqual(self.crew_call("/v1/crews", raw=b"x" * (app.MAX_CREW_BODY + 1))[:2],
                         (413, {"ok": False, "error": "too large", "code": "size"}))
        self.assertEqual(self.crew_call("/v1/crews", self.crew_body(), kind="text/plain")[:2],
                         (415, {"ok": False, "error": "send application/json", "code": "type"}))
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=10)
        try:
            connection.putrequest("POST", app.PREFIX + "/v1/crews")
            connection.putheader("Content-Type", "application/json")
            connection.endheaders()
            answer = connection.getresponse()
            self.assertEqual((answer.status, json.loads(answer.read())),
                             (411, {"ok": False, "error": "length required", "code": "length"}))
        finally:
            connection.close()
        crew = self.post_crew()[1]
        self.assertEqual(self.crew_call("/v1/crews/%s/alive" % crew["id"], {}, crew["token"], kind="text/plain")[0],
                         415)
        # the largest crew there is fits: every field at its most, of four bytes each
        body = self.crew_body(handle="h" * 60, discord="d" * 32, text="\U0001f44d" * 140, ship="\U0001f680" * 40,
                              place="\U0001f680" * 60, tz=-720, channel="X" * 20, version="999.9999.9999.9999")
        raw = json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.assertLessEqual(len(raw), app.MAX_CREW_BODY)
        self.assertEqual(self.crew_call("/v1/crews", raw=raw, address="198.51.100.9")[0], 201)
        self.assertEqual(self.today()["crews:posted"], 2)

    def test_one_crew_per_install_else_per_address(self):
        first = self.post_crew(install=self.ONE)[1]
        # the install is the sender, wherever it sends from
        second = self.post_crew(address="198.51.100.9", install=self.ONE, text="Second try.")[1]
        self.assertEqual(self.listed(), [second["id"]])
        self.assertEqual(self.crew_do(first["id"], "alive", first["token"]), self.GONE)
        # without a number, the address is
        third = self.post_crew(address="198.51.100.7")[1]
        fourth = self.post_crew(address="198.51.100.7")[1]
        other = self.post_crew(address="198.51.100.7", install=self.OTHER)[1]     # another install there: its own
        self.assertEqual(self.listed(), [other["id"], fourth["id"], second["id"]])
        rows = self.crew_rows()
        self.assertEqual([(rows[c["id"]]["ending"], rows[c["id"]]["sender"]) for c in (first, third)],
                         [("replaced", None)] * 2)                                # its sender's token goes with it
        self.assertEqual(len({rows[c["id"]]["sender"] for c in (second, fourth, other)}), 3)
        today = self.today()
        self.assertEqual((today["crews:posted"], today["crews:removed"]), (5, 2))
        self.assertNotIn("crews:ended", today)

    def test_crews_have_limits_of_their_own(self):
        limiter = self.server.RequestHandlerClass.crew_limiter
        self.assertEqual((limiter.per_hour, limiter.per_day, limiter.overall), (6, 20, 1000))
        self.assertEqual((app.CREW_POSTS_PER_HOUR, app.CREW_POSTS_PER_DAY, app.CREW_POSTS_PER_DAY_ALL,
                          app.CREW_LIVE_MOST, app.CREW_REPORTS_PER_DAY), (6, 20, 1000, 300, 20))
        for _ in range(6):
            self.assertEqual(self.post_crew(address="192.0.2.1")[0], 201)    # each ends the one before
        self.assertEqual(self.post_crew(address="192.0.2.1"),
                         (429, {"ok": False, "error": "too many crews, try again later", "code": "limited"}))
        self.assertEqual(self.post_crew(address="192.0.2.1", install=self.ONE)[0], 429)   # by the address
        self.assertEqual(self.post_crew(address="192.0.2.2")[0], 201)
        # the day's two, and everyone's nine
        limiter.per_hour, limiter.per_day, limiter.overall = 100, 2, 9
        self.assertEqual(self.post_crew(address="192.0.2.3")[0], 201)
        self.assertEqual(self.post_crew(address="192.0.2.3")[0], 201)
        self.assertEqual(self.post_crew(address="192.0.2.3")[0], 429)
        self.assertEqual(self.post_crew(address="192.0.2.4")[0], 429)
        # the other routes' limits are others
        self.assertEqual(self.send(address="192.0.2.1")[0], 201)
        self.assertEqual(self.send_feedback(address="192.0.2.1")[0], 201)
        today = self.today()
        self.assertEqual((today["crews:limited"], today["crews:posted"]), (4, 9))
        self.assertNotIn("limited", today)
        self.assertNotIn("feedback:limited", today)

    def test_no_crew_comes_beyond_the_most_live_at_once(self):
        was, app.CREW_LIVE_MOST = app.CREW_LIVE_MOST, 2
        try:
            first = self.post_crew(address="192.0.2.1")[1]
            self.assertEqual(self.post_crew(address="192.0.2.2")[0], 201)
            self.assertEqual(self.post_crew(address="192.0.2.3")[1]["code"], "limited")
            # a sender with a crew live may put another in its place
            self.assertEqual(self.post_crew(address="192.0.2.2")[0], 201)
            # ...and once one has gone, there is room again
            self.assertEqual(self.crew_do(first["id"], "remove", first["token"])[0], 200)
            self.assertEqual(self.post_crew(address="192.0.2.3")[0], 201)
        finally:
            app.CREW_LIVE_MOST = was
        self.assertEqual((self.today()["crews:limited"], len(self.listed())), (1, 2))

    def test_a_crew_lives_while_its_bedrock_gives_a_sign_of_life(self):
        crew = self.post_crew(install=self.ONE)[1]
        number, token = crew["id"], crew["token"]
        status, answer = self.crew_do(number, "alive", token)
        self.assertEqual((status, answer), (200, {"ok": True, "ends": self.crew_rows()[number]["alive"]
                                                  + app.CREW_ALIVE_GRACE}))
        self.assertGreaterEqual(answer["ends"], crew["ends"])
        other = self.post_crew(address="198.51.100.9")[1]
        for wrong in (None, "0" * 32, "not a token", other["token"]):
            self.assertEqual(self.crew_do(number, "alive", wrong), self.NOT_ITS, wrong)
        for unknown in ("0123456789abcdef", "0123456789ABCDEF", "x", "0123456789abcdef0"):
            self.assertEqual(self.crew_do(unknown, "alive", token), self.GONE, unknown)
        # 14 minutes without a sign: live; past the grace: ended, wherever a request finds it
        self.crew_set(number, alive=int(time.time()) - 14 * 60)
        self.assertEqual(self.listed(), [other["id"], number])
        self.crew_set(number, alive=int(time.time()) - app.CREW_ALIVE_GRACE - 2)
        self.assertEqual(self.listed(), [other["id"]])
        self.assertEqual(self.crew_do(number, "alive", token), self.GONE)
        row = self.crew_rows()[number]
        self.assertEqual((row["ending"], row["sender"], row["ended"]), ("quiet", None,
                                                                        row["alive"] + app.CREW_ALIVE_GRACE))
        today = self.today()
        self.assertEqual((today["crews:ended"], today["req:crew-alive"]), (1, 10))

    def test_extend_of_an_older_test_build_is_a_sign_of_life_as_alive_and_never_409(self):
        crew = self.post_crew()[1]
        number, token = crew["id"], crew["token"]
        # twelve hours and more after the post, its old end long past (a row from before 05.12.2026)
        t = int(time.time())
        self.crew_set(number, posted=t - 12 * 3600 - 60, ends=t - 9 * 3600, alive=t - 600)
        for what in ("extend", "extend", "alive", "extend"):
            status, answer = self.crew_do(number, what, token)
            row = self.crew_rows()[number]
            self.assertEqual((status, answer), (200, {"ok": True, "ends": row["alive"] + app.CREW_ALIVE_GRACE}), what)
            self.assertGreaterEqual(row["alive"], t)                    # a sign of life
            self.assertEqual(row["ends"], answer["ends"])
        self.assertEqual(self.listed(), [number])
        self.assertEqual(self.crew_do(number, "extend"), self.NOT_ITS)
        self.assertEqual(self.crew_do("0123456789abcdef", "extend", token), self.GONE)
        # past the grace without a sign, extend finds it gone as alive does
        self.crew_set(number, alive=int(time.time()) - app.CREW_ALIVE_GRACE - 2)
        self.assertEqual(self.crew_do(number, "extend", token), self.GONE)
        today = self.today()
        self.assertEqual((self.crew_rows()[number]["ending"], today["crews:ended"], today["req:crew-extend"]),
                         ("quiet", 1, 6))

    def test_a_crew_alive_every_five_minutes_stays_live_past_three_hours_and_past_twelve(self):
        crew = self.post_crew()[1]
        number, token = crew["id"], crew["token"]
        posted = self.crew_rows()[number]["posted"]
        clock = Clock(posted)
        with mock.patch.object(app, "time", clock):
            # the service's clock five minutes on at a time, and a sign of life at each, as Bedrock sends it
            for step in range(1, 12 * 12 + 2):
                clock.at = posted + step * 300
                self.assertEqual(self.crew_do(number, "alive", token),
                                 (200, {"ok": True, "ends": clock.at + app.CREW_ALIVE_GRACE}), step)
                if step in (37, 145):                                   # 3 h 5 min and 12 h 5 min after the post
                    listed = self.crew_call("/v1/crews")[1]["crews"]
                    self.assertEqual([(c["id"], c["posted"], c["ends"]) for c in listed],
                                     [(number, posted, clock.at + app.CREW_ALIVE_GRACE)], step)
            # ...and once its Bedrock is gone, the grace on from its last sign of life
            last = clock.at
            clock.at = last + app.CREW_ALIVE_GRACE
            self.assertEqual(self.listed(), [number])
            clock.at += 1
            self.assertEqual(self.listed(), [])
        row = self.crew_rows()[number]
        self.assertEqual((row["ending"], row["ended"], row["alive"]), ("quiet", last + app.CREW_ALIVE_GRACE, last))

    def test_a_crew_without_a_sign_of_life_ends_after_the_grace_and_not_before(self):
        crew = self.post_crew()[1]
        number, token = crew["id"], crew["token"]
        posted = self.crew_rows()[number]["posted"]
        self.assertEqual(crew["ends"], posted + app.CREW_ALIVE_GRACE)
        clock = Clock(posted + app.CREW_ALIVE_GRACE)                  # the last second of its grace
        with mock.patch.object(app, "time", clock):
            self.assertEqual([(c["id"], c["ends"]) for c in self.crew_call("/v1/crews")[1]["crews"]],
                             [(number, posted + app.CREW_ALIVE_GRACE)])
            clock.at += 1
            self.assertEqual(self.listed(), [])
            self.assertEqual(self.crew_do(number, "alive", token), self.GONE)
            self.assertEqual(self.crew_do(number, "extend", token), self.GONE)
        row = self.crew_rows()[number]
        self.assertEqual((row["ending"], row["ended"], row["sender"]), ("quiet", posted + app.CREW_ALIVE_GRACE, None))

    def test_crews_from_before_the_change_live_by_their_sign_of_life_alone(self):
        # rows as the live database holds them from before 05.12.2026: ends = posted + 3 h
        t = int(time.time())
        old, quiet, late = (self.post_crew(address="198.51.100.%d" % i)[1] for i in (1, 2, 3))
        self.crew_set(old["id"], posted=t - 4 * 3600, ends=t - 3600, alive=t - 120)        # its 3 h are up
        self.crew_set(quiet["id"], posted=t - 3600, ends=t + 2 * 3600, alive=t - app.CREW_ALIVE_GRACE - 60)
        self.crew_set(late["id"], posted=t - 3 * 3600 + 60, ends=t + 60, alive=t - 60)    # a minute of its 3 h left
        # nothing goes by the column: the sign of life alone
        listed = self.crew_call("/v1/crews")[1]["crews"]
        self.assertEqual([(c["id"], c["ends"]) for c in listed], [(late["id"], t - 60 + app.CREW_ALIVE_GRACE),
                                                                   (old["id"], t - 120 + app.CREW_ALIVE_GRACE)])
        row = self.crew_rows()[quiet["id"]]
        self.assertEqual((row["ending"], row["ended"]), ("quiet", t - 60))
        # a service started on them puts the column right, the ended crew's aside
        app.Store(self.store.path)
        rows = self.crew_rows()
        self.assertEqual([rows[c["id"]]["ends"] for c in (old, quiet, late)],
                         [t - 120 + app.CREW_ALIVE_GRACE, t + 2 * 3600, t - 60 + app.CREW_ALIVE_GRACE])
        # past their old three hours, both live on by their signs of life
        clock = Clock(t + 600)
        with mock.patch.object(app, "time", clock):
            for crew in (old, late):
                self.assertEqual(self.crew_do(crew["id"], "alive", crew["token"]),
                                 (200, {"ok": True, "ends": t + 600 + app.CREW_ALIVE_GRACE}))
            clock.at = t + 600 + app.CREW_ALIVE_GRACE
            self.assertEqual(self.listed(), [late["id"], old["id"]])
            clock.at += 1
            self.assertEqual(self.listed(), [])

    def test_remove_ends_a_crew_at_once(self):
        crew = self.post_crew()[1]
        self.assertEqual(self.crew_do(crew["id"], "remove", "f" * 32), self.NOT_ITS)
        self.assertEqual(self.crew_do(crew["id"], "remove", crew["token"]), (200, {"ok": True}))
        self.assertEqual(self.listed(), [])
        self.assertEqual(self.crew_do(crew["id"], "remove", crew["token"]), self.GONE)
        self.assertEqual(self.crew_do(crew["id"], "alive", crew["token"]), self.GONE)
        row = self.crew_rows()[crew["id"]]
        self.assertEqual((row["ending"], row["sender"]), ("removed", None))
        today = self.today()
        self.assertEqual((today["crews:removed"], today["req:crew-remove"]), (1, 3))
        self.assertNotIn("crews:ended", today)

    def test_three_reports_from_different_senders_hide_a_crew(self):
        crew = self.post_crew(address="198.51.100.1", install=self.ONE)[1]
        number = crew["id"]
        # its own install, from wherever
        self.assertEqual(self.crew_do(number, "report", install=self.ONE, address="192.0.2.50"),
                         (409, {"ok": False, "error": "the sender's own crew", "code": "own"}))
        self.assertEqual(self.crew_do(number, "report", install=self.OTHER), (200, {"ok": True}))
        self.assertEqual(self.crew_do(number, "report", install=self.OTHER, address="192.0.2.9"),
                         (200, {"ok": True}))                       # counted once
        self.assertEqual(self.crew_do(number, "report", address="192.0.2.7"), (200, {"ok": True}))
        self.assertEqual(self.listed(), [number])
        self.assertEqual(self.crew_do(number, "report", address="192.0.2.8"), (200, {"ok": True}))
        self.assertEqual(self.listed(), [])
        self.assertEqual(self.crew_do(number, "report", address="192.0.2.10"), self.GONE)
        self.assertEqual(self.crew_do(number, "alive", crew["token"]), self.GONE)   # its Bedrock: it ended
        row = self.crew_rows()[number]
        self.assertEqual((row["ended"], row["sender"]), (None, None))
        self.assertTrue(self.now <= row["hidden"] <= time.time() + 1)
        today = self.today()
        self.assertEqual((today["crews:reported"], today["crews:hidden"], today["req:crew-report"]), (3, 1, 6))
        self.assertNotIn("crews:ended", today)

    def test_a_crew_sent_without_a_number_is_its_addresses_own(self):
        crew = self.post_crew(address="198.51.100.7")[1]
        self.assertEqual(self.crew_do(crew["id"], "report", address="198.51.100.7")[1]["code"], "own")
        # an install behind the same address is another sender
        self.assertEqual(self.crew_do(crew["id"], "report", address="198.51.100.7", install=self.ONE)[0], 200)

    def test_an_address_reports_so_many_crews_a_day(self):
        limiter = self.server.RequestHandlerClass.crew_report_limiter
        self.assertEqual((limiter.per_hour, limiter.per_day), (20, 20))
        limiter.per_hour = limiter.per_day = 2
        numbers = [self.post_crew(address="198.51.100.%d" % i)[1]["id"] for i in range(3)]
        self.assertEqual(self.crew_do(numbers[0], "report", address="192.0.2.1")[0], 200)
        self.assertEqual(self.crew_do(numbers[1], "report", address="192.0.2.1")[0], 200)
        self.assertEqual(self.crew_do(numbers[0], "report", address="192.0.2.1")[0], 200)   # again: not counted
        self.assertEqual(self.crew_do(numbers[2], "report", address="192.0.2.1"),
                         (429, {"ok": False, "error": "too many reports, try again later", "code": "limited"}))
        self.assertEqual(self.crew_do(numbers[2], "report", address="192.0.2.1", install=self.ONE)[0], 429)
        self.assertEqual(self.crew_do(numbers[2], "report", address="192.0.2.2")[0], 200)
        today = self.today()
        self.assertEqual((today["crews:reported"], today["crews:limited"]), (3, 2))
        self.assertTrue(all(len(k) == 32 for k in limiter.seen))         # no address in it

    def test_the_operator_drops_a_crew_hidden_or_not(self):
        live = self.post_crew(address="198.51.100.1")[1]["id"]
        hidden = self.post_crew(address="198.51.100.2")[1]["id"]
        for i in range(3):
            self.crew_do(hidden, "report", address="192.0.2.%d" % i)
        # through nginx it is not there, and that is all it says
        self.assertEqual(self.crew_do(live, "drop", address="198.51.100.9"), (404, {"ok": False, "error": "not found"}))
        self.assertEqual(self.listed(), [live])
        for number in (live, hidden):
            self.assertEqual(self.crew_do(number, "drop", address=None), (200, {"ok": True}))
        for number in (live, "0123456789abcdef"):
            self.assertEqual(self.crew_do(number, "drop", address=None),
                             (404, {"ok": False, "error": "no such crew, or it ended", "code": "gone"}))
        self.assertEqual(self.listed(), [])
        rows = self.crew_rows()
        self.assertEqual([rows[number]["ending"] for number in (live, hidden)], ["dropped", "dropped"])
        self.assertEqual(self.get("/v1/stats")[1]["crews"]["hidden"], [])     # dropped, it is done with
        today = self.today()
        self.assertEqual((today["crews:dropped"], today["req:crew-drop"]), (2, 1))   # the one through nginx

    def test_the_admin_view_gets_the_crews_by_day_the_live_ones_and_the_hidden(self):
        self.assertEqual(self.get("/v1/stats")[1]["crews"], {"days": [], "live": 0, "hidden": []})
        self.post_crew(address="198.51.100.1")
        gone = self.post_crew(address="198.51.100.2")[1]
        hidden = self.post_crew(address="198.51.100.3", handle="Griefer", text="Hidden by reports.")[1]
        quiet = self.post_crew(address="198.51.100.4")[1]
        self.crew_do(gone["id"], "remove", gone["token"])
        for i in range(3):
            self.crew_do(hidden["id"], "report", address="192.0.2.%d" % i)
        self.crew_set(quiet["id"], alive=int(time.time()) - app.CREW_ALIVE_GRACE - 5)
        self.assertEqual(self.get("/v1/stats", "198.51.100.7")[0], 404)       # through nginx it is not there
        code, stats = self.get("/v1/stats?days=7")
        row = self.crew_rows()[hidden["id"]]
        self.assertEqual((code, stats["crews"]), (200, {
            "days": [{"day": app.utc_day(time.time()), "posted": 4, "reported": 3, "hidden": 1, "removed": 1,
                      "ended": 1}],
            "live": 1,
            "hidden": [{"id": hidden["id"], "handle": "Griefer", "discord": ".ravaxx", "text": "Hidden by reports.",
                        "ship": "Argo MOLE", "place": "Nyx - Keeger Belt", "tz": 60, "channel": "LIVE",
                        "posted": row["posted"], "ends": row["ends"], "linked": False, "name": "", "voice": "",
                        "reports": 3}]}))
        # never a sender's token
        db = sqlite3.connect(self.store.path)
        try:
            senders = [r[0] for r in db.execute("SELECT sender FROM crew_reports UNION SELECT sender FROM crews"
                                                " WHERE sender IS NOT NULL")]
        finally:
            db.close()
        self.assertEqual(len(senders), 4)
        for sender in senders:
            self.assertNotIn(sender, json.dumps(stats))

    def test_health_counts_the_live_crews(self):
        self.assertEqual(self.call("/v1/health")[1]["crews"], 0)
        first = self.post_crew(address="198.51.100.1")[1]
        self.post_crew(address="198.51.100.2")
        self.post_crew(address="198.51.100.3")
        self.crew_do(first["id"], "remove", first["token"])
        self.assertEqual(self.call("/v1/health")[1]["crews"], 2)

    def test_crews_go_minutes_after_they_ended_and_a_hidden_one_after_two_days(self):
        t = int(time.time())
        crews = {name: self.post_crew(address="198.51.100.%d" % i)[1]
                 for i, name in enumerate(("removed", "posted", "given up", "hidden", "quiet", "live", "left"))}
        number = {name: crew["id"] for name, crew in crews.items()}
        for name in ("removed", "posted", "given up", "left"):
            self.crew_do(number[name], "remove", crews[name]["token"])
        for i in range(3):
            self.crew_do(number["hidden"], "report", address="192.0.2.%d" % i)
        # a post in Discord that is not deleted yet, one given up, one nobody deletes
        self.crew_set(number["posted"], message="1300000000000000001", ended=t)
        self.crew_set(number["given up"], message="1300000000000000002", mirror_gave_up=t, ended=t)
        self.crew_set(number["left"], message="1300000000000000003", ended=t)
        self.crew_set(number["removed"], ended=t)
        self.crew_set(number["quiet"], alive=t - app.CREW_ALIVE_GRACE - 60)
        self.crew_set(number["live"], alive=t + 60 * 3600, ends=t + 60 * 3600)

        def left(at):
            self.store.prune(at)
            return sorted(name for name, n in number.items() if n in self.crew_rows())

        everything = sorted(number)
        self.assertEqual(left(t + 5 * 60), everything)                      # the quiet one ended, all kept
        self.assertEqual(self.crew_rows()[number["quiet"]]["ending"], "quiet")
        self.assertEqual(left(t + 11 * 60), ["hidden", "left", "live", "posted"])
        self.crew_set(number["posted"], message=None)                       # its post deleted
        self.assertEqual(left(t + 12 * 60), ["hidden", "left", "live"])
        self.assertEqual(left(t + 47 * 3600), ["hidden", "left", "live"])
        db = sqlite3.connect(self.store.path)
        try:
            self.assertEqual(db.execute("SELECT COUNT(*) FROM crew_reports").fetchone()[0], 3)
        finally:
            db.close()
        # two days on, a hidden crew goes, its reports with it - and so does a row nobody deleted the post of
        self.assertEqual(left(t + 48 * 3600 + 60), ["live"])
        db = sqlite3.connect(self.store.path)
        try:
            self.assertEqual(db.execute("SELECT COUNT(*) FROM crew_reports").fetchone()[0], 0)
        finally:
            db.close()
        self.assertEqual(self.today()["crews:ended"], 1)

    def test_a_database_from_before_the_crews_gets_their_table(self):
        self.send()
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("DROP TABLE crews")
                db.execute("DROP TABLE crew_reports")
        finally:
            db.close()
        app.Store(self.store.path)
        self.assertEqual(self.post_crew()[0], 201)
        self.assertEqual((self.store.count(), self.store.crews_live(int(time.time()))), (1, 1))

    # ---------------------------------------------------------------- Discord's #crew-finder

    BOT = "fake.bot-token_0123456789abcdefXYZ"     # a bot token as far as its form goes, and nobody's
    CHANNEL, ROLE = "1300000000000000077", "1300000000000000099"
    POSTS = "https://discord.invalid/api/v10/channels/1300000000000000077/messages"

    def discord(self, *answers):
        # never Discord itself: the opener is a fake, and Discord's address made one that resolves nowhere
        if app.DISCORD_API == "https://discord.com/api/v10":
            app.DISCORD_API = "https://discord.invalid/api/v10"
            self.addCleanup(setattr, app, "DISCORD_API", "https://discord.com/api/v10")
        return FakeDiscord(*answers)

    def mirror(self, fake, role=None):
        return app.CrewMirror(self.store, self.BOT, self.CHANNEL, self.ROLE if role is None else role, fake)

    def run_mirror(self, mirror, now=None):
        # steps until there is nothing to do now
        now = time.time() if now is None else now
        for _ in range(50):
            if mirror.step(now) > 0:
                return
        self.fail("the mirror never rests")

    def until(self, check, seconds=10):
        end = time.time() + seconds
        while not check():
            if time.time() > end:
                self.fail("not within %d s" % seconds)
            time.sleep(0.02)

    def test_the_mirror_posts_a_crew_as_the_contract_has_it(self):
        self.assertEqual((app.DISCORD_API, app.DISCORD_AGENT),
                         ("https://discord.com/api/v10", "DiscordBot (https://the-forsaken.org/bedrock, 1)"))
        fake = self.discord()
        text = "Need *2* gunners_ ~now~ `x` | > # - + [a](b) <@123> @everyone: ok \\"
        crew = self.post_crew(handle="Rav_axx-2", text=text, channel="PTU")[1]
        self.run_mirror(self.mirror(fake))
        self.assertEqual(len(fake.requests), 1)
        method, url, headers, body, timeout = fake.requests[0]
        self.assertEqual((method, url, timeout), ("POST", self.POSTS, 15))
        self.assertEqual(headers, {"Authorization": "Bot " + self.BOT, "Content-type": "application/json",
                                   "User-agent": "DiscordBot (https://the-forsaken.org/bedrock, 1)"})
        self.assertEqual(body, {
            "content": "<@&1300000000000000099>",
            "allowed_mentions": {"parse": [], "roles": ["1300000000000000099"]},
            "nonce": crew["id"], "enforce_nonce": True,
            "embeds": [{"title": "Rav\\_axx\\-2 is looking for crew",
                        "description": "Need \\*2\\* gunners\\_ \\~now\\~ \\`x\\` \\| \\> \\# \\- \\+ \\[a\\]\\(b\\)"
                                       " \\<\\@123\\> \\@everyone\\: ok \\\\",
                        "color": 15643206,
                        "fields": [{"name": "Ship", "value": "Argo MOLE", "inline": True},
                                   {"name": "Where", "value": "Nyx \\- Keeger Belt", "inline": True},
                                   {"name": "Time zone", "value": "UTC+1", "inline": True},
                                   {"name": "Game", "value": "PTU", "inline": True},
                                   {"name": "Discord", "value": ".ravaxx", "inline": False}],
                        "footer": {"text": "From Bedrock"}}]})
        self.assertEqual(self.crew_rows()[crew["id"]]["message"], fake.made[0])
        # without a role, ship or place, in LIVE, west of UTC
        second = self.post_crew(address="198.51.100.2", ship="", place="", tz=-300, channel="LIVE",
                                discord="rav_axx")[1]
        self.run_mirror(self.mirror(fake, role=""))
        self.assertEqual(fake.requests[1][3], {
            "allowed_mentions": {"parse": [], "roles": []},
            "nonce": second["id"], "enforce_nonce": True,
            "embeds": [{"title": "Ravaxx is looking for crew",
                        "description": "MOLE run in the Keeger Belt, need 2 turret operators.",
                        "color": 15643206,
                        "fields": [{"name": "Time zone", "value": "UTC\u22125", "inline": True},
                                   {"name": "Discord", "value": "rav\\_axx", "inline": False}],
                        "footer": {"text": "From Bedrock"}}]})
        self.assertEqual(len(fake.requests), 2)
        # Game for a channel other than "" and LIVE
        row = dict(self.crew_rows()[crew["id"]])
        for channel, game in (("", []), ("LIVE", []), ("PTU", ["PTU"]), ("TECH-PREVIEW", ["TECH\\-PREVIEW"])):
            fields = app.crew_message(dict(row, channel=channel))["embeds"][0]["fields"]
            self.assertEqual([f["value"] for f in fields if f["name"] == "Game"], game)

    def test_a_post_writes_the_time_zone_so_and_escapes_what_the_player_typed(self):
        for minutes, written in ((0, "UTC"), (60, "UTC+1"), (-300, "UTC\u22125"), (330, "UTC+5:30"),
                                 (345, "UTC+5:45"), (-570, "UTC\u22129:30"), (-30, "UTC\u22120:30"), (840, "UTC+14"),
                                 (-720, "UTC\u221212")):
            self.assertEqual(app.utc_offset(minutes), written)
        self.assertEqual(app.discord_escape("\\*_~`|>#-+[]()<@:"),
                         "\\\\\\*\\_\\~\\`\\|\\>\\#\\-\\+\\[\\]\\(\\)\\<\\@\\:")
        for kept in ("a.b, c! 2.5 SCU? & \"q\" 'x' = % $ ^ {} / \u00e9 \u2013 \U0001f680", ".ravaxx", "LIVE"):
            self.assertEqual(app.discord_escape(kept), kept)

    def test_the_mirror_deletes_a_crews_post_however_it_ends(self):
        fake = self.discord()
        mirror = self.mirror(fake)
        hows = ("removed", "replaced", "hidden", "dropped", "quiet", "hours", "live")
        crews = {how: self.post_crew(address="198.51.100.%d" % i)[1] for i, how in enumerate(hows)}
        self.run_mirror(mirror)
        self.assertEqual([r[0] for r in fake.requests], ["POST"] * 7)
        message = {how: self.crew_rows()[crews[how]["id"]]["message"] for how in hows}
        self.assertEqual([message[how] for how in hows], fake.made)
        self.crew_do(crews["removed"]["id"], "remove", crews["removed"]["token"])
        new = self.post_crew(address="198.51.100.1", text="The same sender, a new crew.")[1]
        for i in range(3):
            self.crew_do(crews["hidden"]["id"], "report", address="192.0.2.%d" % i)
        self.crew_do(crews["dropped"]["id"], "drop", address=None)
        t = int(time.time())
        self.crew_set(crews["quiet"]["id"], alive=t - app.CREW_ALIVE_GRACE - 1)
        self.crew_set(crews["hours"]["id"], ends=t - 1)                  # its 3 h up, as a row from before 05.12.
        del fake.requests[:]
        self.run_mirror(mirror)
        # the posts that went first, then the new crew's
        self.assertEqual([(r[0], r[1]) for r in fake.requests],
                         [("DELETE", self.POSTS + "/" + message[how]) for how in hows[:5]] + [("POST", self.POSTS)])
        self.assertEqual([r[3] for r in fake.requests[:5]], [None] * 5)
        rows = self.crew_rows()
        self.assertEqual([rows[crews[how]["id"]]["message"] for how in hows],
                         [None] * 5 + [message["hours"], message["live"]])
        self.assertEqual(rows[new["id"]]["message"], fake.made[-1])
        self.assertEqual(self.listed(), [new["id"], crews["live"]["id"], crews["hours"]["id"]])
        self.assertIsNotNone(rows[crews["hidden"]["id"]]["hidden"])        # kept, for the operator

    def test_the_mirror_waits_as_long_as_a_429_asks(self):
        fake = self.discord((429, {"message": "You are being rate limited.", "retry_after": 2.5, "global": False}),
                            (429, None, {"Retry-After": "7"}))
        mirror = self.mirror(fake)
        crew = self.post_crew()[1]
        t = time.time()
        self.assertEqual(mirror.step(t), 2.5)
        self.assertEqual(mirror.step(t + 1), 1.5)              # no request meanwhile
        self.assertEqual(len(fake.requests), 1)
        self.assertEqual(mirror.step(t + 2.5), 7)              # its Retry-After, where it has no JSON
        self.assertEqual(mirror.step(t + 9.5), 0)
        row = self.crew_rows()[crew["id"]]
        self.assertEqual((row["message"], row["mirror_tries"], row["mirror_failing"]), (fake.made[0], 0, None))
        self.assertEqual(len(fake.requests), 3)
        wait = app.CrewMirror.retry_after
        self.assertEqual([wait({"retry_after": 1e12}, {}), wait({"retry_after": 0}, {}),
                          wait({"retry_after": "soon"}, {"Retry-After": "3"}), wait([], {"Retry-After": "1.5"})],
                         [3600, 0, 3, 1.5])
        for answer in ({"retry_after": float("nan")}, {"retry_after": -1}, {"retry_after": True},
                       {"retry_after": None}, None):
            self.assertIsNone(wait(answer, {}), answer)
        # ...and one that gives no time is a failure as any other
        other = self.post_crew(address="198.51.100.9")[1]
        fake.answers.append((429, {"message": "slow down"}))
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(mirror.step(t + 10), 1)
        self.assertIn("crew mirror: the post of crew %s failed: HTTP 429 without a retry_after; again in 1 s"
                      % other["id"], log.getvalue())
        self.assertEqual(self.crew_rows()[other["id"]]["mirror_tries"], 1)

    def test_the_mirror_backs_off_while_discord_fails(self):
        fake = self.discord((503, {"message": "upstream connect error", "code": 0}), (502, None),
                            urllib.error.URLError(ConnectionRefusedError(10061, "refused")), TimeoutError("timed out"),
                            http.client.RemoteDisconnected("closed"), ConnectionResetError(10054, "reset"),
                            (500, b"<html>Internal Server Error</html>"), (504, None), (520, None), (503, None))
        mirror = self.mirror(fake)
        crew = self.post_crew()[1]
        first = t = time.time()
        waits = []
        with contextlib.redirect_stderr(io.StringIO()) as log:
            for _ in range(10):
                waits.append(mirror.step(t))
                t += waits[-1]
        self.assertEqual(waits, [1, 2, 4, 8, 16, 32, 64, 128, 256, 300])
        row = self.crew_rows()[crew["id"]]
        self.assertEqual((row["message"], row["mirror_tries"], row["mirror_failing"], row["mirror_next"]),
                         (None, 10, int(first), int(t)))
        lines = [line for line in log.getvalue().splitlines() if line.startswith("crew mirror:")]
        self.assertEqual(len(lines), 10)
        self.assertEqual(lines[0], "crew mirror: the post of crew %s failed: HTTP 503 (0 upstream connect error);"
                                   " again in 1 s" % crew["id"])
        self.assertTrue(lines[2].startswith("crew mirror: the post of crew %s failed: no answer (URLError:"
                                            % crew["id"]), lines[2])
        self.assertTrue(lines[6].endswith("failed: HTTP 500; again in 64 s"), lines[6])
        # Discord is back
        self.assertEqual(mirror.step(t), 0)
        row = self.crew_rows()[crew["id"]]
        self.assertEqual((row["message"], row["mirror_tries"], row["mirror_failing"], row["mirror_next"]),
                         (fake.made[0], 0, None, None))
        self.assertEqual((mirror.failures, len(fake.requests)), (0, 11))

    def test_a_deletion_answered_404_is_done(self):
        fake = self.discord()
        mirror = self.mirror(fake)
        crew = self.post_crew()[1]
        self.run_mirror(mirror)
        self.crew_do(crew["id"], "remove", crew["token"])
        fake.answers.append((404, {"message": "Unknown Message", "code": 10008}))
        self.run_mirror(mirror)
        self.assertEqual([r[0] for r in fake.requests], ["POST", "DELETE"])
        row = self.crew_rows()[crew["id"]]
        self.assertEqual((row["message"], row["mirror_tries"], row["mirror_gave_up"]), (None, 0, None))
        # a post answered 404 - no such channel - is a failure
        other = self.post_crew(address="198.51.100.9")[1]
        fake.answers.append((404, {"message": "Unknown Channel", "code": 10003}))
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(mirror.step(time.time()), 1)
        self.assertIn("failed: HTTP 404 (10003 Unknown Channel); again in 1 s", log.getvalue())
        self.assertEqual(self.crew_rows()[other["id"]]["mirror_tries"], 1)

    def test_a_post_or_its_deletion_that_fails_for_a_day_is_given_up(self):
        fake = self.discord()
        mirror = self.mirror(fake)
        crew = self.post_crew()[1]
        self.run_mirror(mirror)
        message = self.crew_rows()[crew["id"]]["message"]
        self.crew_do(crew["id"], "remove", crew["token"])
        fake.answers += [(503, None)] * 3
        t = time.time()
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(mirror.step(t), 1)
            self.assertEqual(mirror.step(t + 86399), 2)        # a day less a second: once more
            self.assertEqual(mirror.step(t + 86401), 4)
            self.assertEqual(mirror.step(t + 86405), app.CREW_MIRROR_IDLE)
        self.assertEqual(log.getvalue().splitlines()[-1],
                         "crew mirror: gave up deleting crew %s's post, message %s, after failing for a day: HTTP 503"
                         % (crew["id"], message))
        self.assertEqual(len(fake.requests), 4)
        row = self.crew_rows()[crew["id"]]
        self.assertEqual((row["message"], row["mirror_gave_up"]), (message, int(t + 86401)))
        # nobody deletes that post now: its row goes as one without a post
        self.store.prune(row["ended"] + 11 * 60)
        self.assertNotIn(crew["id"], self.crew_rows())
        # a post: given up after a day, and the crew is listed in Bedrock all the same
        live = self.post_crew(address="198.51.100.9")[1]
        self.crew_set(live["id"], mirror_failing=int(time.time()) - 86400)
        fake.answers.append((500, None))
        again = self.mirror(fake)
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(again.step(time.time()), 1)
            self.assertEqual(again.step(time.time() + 1), app.CREW_MIRROR_IDLE)
        self.assertIn("crew mirror: gave up the post of crew %s after failing for a day: HTTP 500" % live["id"],
                      log.getvalue())
        self.assertEqual((len(fake.requests), self.listed()), (5, [live["id"]]))
        # posted, but Discord gave no id to delete it by: given up, rather than posted again
        third = self.post_crew(address="198.51.100.10")[1]
        fake.answers.append((200, {"type": 0}))
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.run_mirror(again, time.time() + 1)
        self.assertIn("crew %s was posted, but Discord gave no message id" % third["id"], log.getvalue())
        self.assertEqual(len(fake.requests), 6)
        self.assertIsNotNone(self.crew_rows()[third["id"]]["mirror_gave_up"])

    def test_the_mirror_does_at_start_up_what_was_left_undone(self):
        crews = [self.post_crew(address="198.51.100.%d" % i)[1] for i in range(6)]
        numbers = [crew["id"] for crew in crews]
        # the database as the service left it: 0 not posted yet; 1 posted, then removed, and 2 posted, then
        # hidden, their posts not deleted yet; 3 posted and live; 4 removed, its deletion given up; 5 removed
        # before it was posted
        for i in (1, 2, 3, 4):
            self.crew_set(numbers[i], message=str(1300000000000000100 + i))
        for i in (1, 4, 5):
            self.crew_do(numbers[i], "remove", crews[i]["token"])
        for j in range(3):
            self.crew_do(numbers[2], "report", address="192.0.2.%d" % j)
        self.crew_set(numbers[4], mirror_gave_up=int(time.time()))
        fake = self.discord()
        self.run_mirror(self.mirror(fake))
        self.assertEqual([(r[0], r[1]) for r in fake.requests],
                         [("DELETE", self.POSTS + "/1300000000000000101"),
                          ("DELETE", self.POSTS + "/1300000000000000102"), ("POST", self.POSTS)])
        rows = self.crew_rows()
        self.assertEqual([rows[n]["message"] for n in numbers],
                         [fake.made[0], None, None, "1300000000000000103", "1300000000000000104", None])

    def test_the_bot_token_comes_from_its_file_and_goes_into_no_log_line(self):
        path = os.path.join(self.folder.name, "discord_bot_token")
        self.assertIsNone(app.discord_token(path))                     # no file
        for content in ("", "short", "two words, more than twenty", self.BOT + "\nsecond line", "\x00" * 30):
            with open(path, "w", encoding="utf-8") as f:
                f.write(content)
            with contextlib.redirect_stderr(io.StringIO()) as log:
                self.assertIsNone(app.discord_token(path), content)
            self.assertEqual(log.getvalue(), "crew mirror: %s holds no bot token\n" % path)
        with open(path, "w", encoding="utf-8-sig", newline="") as f:  # as Notepad writes it
            f.write(self.BOT + "\r\n")
        self.assertEqual(app.discord_token(path), self.BOT)
        # what Discord or urllib says, with the token in it, is logged without it
        fake = self.discord((401, {"message": "401: Unauthorized Bot " + self.BOT, "code": 0}),
                            ValueError("Invalid header value b'Bot %s\\r\\n'" % self.BOT),
                            (503, {"message": "Bot " + self.BOT}),
                            urllib.error.URLError("no route for Bot " + self.BOT))
        mirror = self.mirror(fake)
        crew = self.post_crew()[1]
        t = time.time()
        with contextlib.redirect_stderr(io.StringIO()) as log:
            for wait in (1, 2, 4, 8):
                self.assertEqual(mirror.step(t), wait)
                t += wait
        self.assertEqual(log.getvalue().count("crew mirror: the post of crew %s failed" % crew["id"]), 4)
        self.assertEqual(log.getvalue().count("Bot ***"), 4)
        self.assertNotIn(self.BOT, log.getvalue())
        # ...and what breaks the thread's step
        def broken(now):
            raise sqlite3.OperationalError("disk I/O error, Bot " + self.BOT)
        self.store.crew_mirror_next = broken
        with contextlib.redirect_stderr(io.StringIO()) as log:
            mirror.resume = 0
            mirror.start()
            try:
                self.until(lambda: "OperationalError" in log.getvalue())
            finally:
                mirror.stop()
                mirror.thread.join(5)
        self.assertFalse(mirror.thread.is_alive())
        self.assertIn("crew mirror: OperationalError: disk I/O error, Bot ***\n", log.getvalue())
        self.assertNotIn(self.BOT, log.getvalue())
        del self.store.crew_mirror_next
        # nor into an answer, nor the database
        for route in ("/v1/crews", "/v1/health", "/v1/stats"):
            request = urllib.request.Request(self.base + route)
            with urllib.request.urlopen(request, timeout=10) as answer:
                self.assertNotIn(self.BOT.encode(), answer.read())
        self.assertNotIn(self.BOT.encode(), self.kept_bytes())

    def test_the_mirror_runs_beside_the_service_with_a_token_and_a_channel(self):
        fake = self.discord()
        path = os.path.join(self.folder.name, "discord_bot_token")
        was = (app.DISCORD_TOKEN_FILE, app.CREW_DISCORD_CHANNEL, app.CREW_PING_ROLE)
        for name, value in zip(("DISCORD_TOKEN_FILE", "CREW_DISCORD_CHANNEL", "CREW_PING_ROLE"), was):
            self.addCleanup(setattr, app, name, value)
        self.assertEqual(was, ("/data/discord_bot_token", "", ""))
        app.DISCORD_TOKEN_FILE, app.CREW_DISCORD_CHANNEL, app.CREW_PING_ROLE = path, self.CHANNEL, ""
        with contextlib.redirect_stdout(io.StringIO()) as said:
            self.assertIsNone(app.crew_mirror(self.store, fake))
            with open(path, "w", encoding="utf-8") as f:
                f.write(self.BOT)
            app.CREW_DISCORD_CHANNEL = " "
            self.assertIsNone(app.crew_mirror(self.store, fake))
            app.CREW_DISCORD_CHANNEL = "#crew-finder"
            self.assertIsNone(app.crew_mirror(self.store, fake))
            app.CREW_DISCORD_CHANNEL, app.CREW_PING_ROLE = self.CHANNEL, "@Crew ping"
            fake.gate.clear()                                           # Discord says nothing till the test lets it
            mirror = app.crew_mirror(self.store, fake)
        try:
            self.assertEqual(said.getvalue().splitlines(), [
                "bedrock-api: crews not mirrored to Discord, no bot token in " + path,
                "bedrock-api: crews not mirrored to Discord, no channel (BEDROCK_CREW_CHANNEL)",
                "bedrock-api: crews not mirrored to Discord, BEDROCK_CREW_CHANNEL is no channel id",
                "bedrock-api: BEDROCK_CREW_PING_ROLE is no role id, so a crew pings nobody",
                "bedrock-api: crews mirrored to Discord, channel 1300000000000000077, pinging nobody"])
            self.assertTrue(mirror.thread.is_alive())
            # Bedrock's answer does not wait for Discord
            crew = self.post_crew()[1]
            self.until(lambda: len(fake.requests) == 1)
            self.assertIsNone(self.crew_rows()[crew["id"]]["message"])
            fake.gate.set()
            self.until(lambda: self.crew_rows()[crew["id"]]["message"] == fake.made[0])
            self.assertEqual(fake.requests[0][3]["allowed_mentions"], {"parse": [], "roles": []})
            self.assertEqual(self.crew_do(crew["id"], "remove", crew["token"])[0], 200)
            self.until(lambda: self.crew_rows()[crew["id"]]["message"] is None)
            self.assertEqual([r[0] for r in fake.requests], ["POST", "DELETE"])
        finally:
            fake.gate.set()
            mirror.stop()
            mirror.thread.join(5)
        self.assertFalse(mirror.thread.is_alive())


    # ---------------------------------------------------------------- the Discord link and rep (CONTRACT_link.md)

    SECRET = "5ec7e7" + "0123456789abcdef" * 3 + "a1b2c3d4e5"    # 64 lowercase hex, nobody's
    A, B, C = "1300000000000000501", "1300000000000000502", "1300000000000000503"
    TEST_CHANNEL = "1578715522554404864"
    TESTS = "https://discord.invalid/api/v10/channels/1578715522554404864/messages"
    NOT_THERE = (404, {"ok": False, "error": "not found"})

    def secret_file(self, content=None):
        # the bot's secret in a file of the test's own, as BEDROCK_LINK_SECRET_FILE names it
        path = os.path.join(self.folder.name, "link_secret")
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(self.SECRET + "\n" if content is None else content)
        if app.LINK_SECRET_FILE != path:
            self.addCleanup(setattr, app, "LINK_SECRET_FILE", app.LINK_SECRET_FILE)
            app.LINK_SECRET_FILE = path
        return path

    def bot(self, path, body=None, secret=None, raw=None, kind="application/json"):
        # as the bot sends it: through nginx, with the secret
        status, answer, _ = self.crew_call(path, body, raw=raw, kind=kind, address="198.51.100.250",
                                           headers=[("X-Bedrock-Bot", self.SECRET if secret is None else secret)])
        return status, answer

    def code_for(self, account=None, name="ravaxx"):
        status, answer = self.bot("/v1/link/codes", {"discord_id": account or self.A, "discord_name": name})
        self.assertEqual(status, 201, answer)
        return answer["code"]

    def link(self, code, handle="Ravaxx", address="203.0.113.1", **changes):
        # as Bedrock sends it: X-Bedrock-Install, its User-Agent, the handle off Game.log
        body = dict({"code": code, "handle": handle, "version": "5.0.0"}, **changes)
        return self.crew_call("/v1/link", body, address=address, install=self.ONE)[:2]

    def state(self, handle):
        return self.crew_call("/v1/link/" + handle)[:2]

    def rep(self, account, plus, minus, recent=()):
        return self.bot("/v1/link/rep", {"discord_id": account, "plus": plus, "minus": minus, "recent": list(recent)})

    @staticmethod
    def vote(value, at, reason="Good miner, shared the haul fairly.", giver="Some Giver"):
        return {"value": value, "reason": reason, "giver": giver, "at": at}

    def links(self):
        db = sqlite3.connect(self.store.path)
        try:
            return [tuple(row) for row in db.execute(
                "SELECT handle_key, handle, discord_id, discord_name, until IS NULL FROM links ORDER BY id")]
        finally:
            db.close()

    def test_a_code_is_made_for_an_account_as_the_contract_has_it(self):
        self.secret_file()
        t = int(time.time())
        status, answer = self.bot("/v1/link/codes", {"discord_id": self.A, "discord_name": "Ravaxx"})
        self.assertEqual((status, sorted(answer), answer["ok"], answer["handle"]),
                         (201, ["code", "expires", "handle", "ok"], True, ""))
        self.assertRegex(answer["code"], r"^[ABCDEFGHJKMNPQRSTUVWXYZ23456789]{6}\Z")
        self.assertTrue(t + 600 <= answer["expires"] <= time.time() + 600)
        # of the code only its sha256 is kept, with the account - its name lowercase - and the end
        db = sqlite3.connect(self.store.path)
        try:
            self.assertEqual(db.execute("SELECT discord_id, discord_name, code_hash, until FROM link_codes").fetchall(),
                             [(self.A, "ravaxx", hashlib.sha256(answer["code"].encode()).hexdigest(), answer["expires"])])
        finally:
            db.close()
        self.assertNotIn(answer["code"].encode(), self.kept_bytes())
        # the codes are made with secrets, of the 31 letters and digits that cannot be mistaken
        self.assertEqual(app.LINK_CODE_LETTERS, "ABCDEFGHJKMNPQRSTUVWXYZ23456789")
        made = {self.code_for(account="13000000000000006%02d" % i) for i in range(40)}
        self.assertEqual(len(made), 40)
        self.assertFalse(set("".join(made)) & set("0O1IL"))
        # a new code for the same account ends its older one
        newer = self.code_for()
        self.assertEqual(self.link(answer["code"])[0], 404)
        self.assertEqual(self.link(newer)[0], 200)
        # ...and says which handle the account holds now
        self.assertEqual(self.bot("/v1/link/codes", {"discord_id": self.A, "discord_name": "ravaxx"})[1]["handle"],
                         "Ravaxx")
        # what does not fit
        for body, code in (([self.A], "json"), ({"discord_name": "ravaxx"}, "discord_id"),
                           ({"discord_id": "0130", "discord_name": "ravaxx"}, "discord_id"),
                           ({"discord_id": "1" * 21, "discord_name": "ravaxx"}, "discord_id"),
                           ({"discord_id": 1300000000000000501, "discord_name": "ravaxx"}, "discord_id"),
                           ({"discord_id": "13a", "discord_name": "ravaxx"}, "discord_id"),
                           ({"discord_id": self.B}, "discord_name"),
                           ({"discord_id": self.B, "discord_name": "r"}, "discord_name"),
                           ({"discord_id": self.B, "discord_name": "rav..axx"}, "discord_name"),
                           ({"discord_id": self.B, "discord_name": "rav axx"}, "discord_name"),
                           ({"discord_id": self.B, "discord_name": "x" * 33}, "discord_name")):
            status, answer = self.bot("/v1/link/codes", body)
            self.assertEqual((status, answer["ok"], answer["code"]), (400, False, code), body)
        self.assertEqual(self.bot("/v1/link/codes", raw=b"{\"discord_id\": ")[1]["code"], "json")
        self.assertEqual(self.bot("/v1/link/codes", {"discord_id": "9", "discord_name": "ab"})[0], 201)

    def test_more_than_six_codes_an_hour_for_one_account_are_limited(self):
        self.secret_file()
        for _ in range(app.LINK_CODES_PER_HOUR - 1):
            self.code_for()
        last = self.code_for()
        self.assertEqual(self.bot("/v1/link/codes", {"discord_id": self.A, "discord_name": "ravaxx"}),
                         (429, {"ok": False, "error": "too many codes for this account, try again in an hour",
                                "code": "limited"}))
        # the code made last still holds, and another account is not held back
        self.assertEqual(self.link(last)[0], 200)
        self.assertEqual(self.bot("/v1/link/codes", {"discord_id": self.B, "discord_name": "other"})[0], 201)
        self.assertEqual(app.LINK_CODES_PER_HOUR, 6)

    def test_the_bots_routes_without_its_secret_answer_as_routes_that_are_not_there(self):
        nothing = self.crew_call("/v1/nothing", {})[:2]
        self.assertEqual(nothing, self.NOT_THERE)
        account = {"discord_id": self.A, "discord_name": "ravaxx"}
        rep = {"discord_id": self.A, "plus": 1, "minus": 0, "recent": []}
        tries = [("/v1/link/codes", account), ("/v1/link/unlink", {"discord_id": self.A}), ("/v1/link/rep", rep)]
        # no file on the service, with or without a secret sent
        self.assertEqual(app.link_secret(os.path.join(self.folder.name, "none")), None)
        was = app.LINK_SECRET_FILE
        app.LINK_SECRET_FILE = os.path.join(self.folder.name, "none")
        self.addCleanup(setattr, app, "LINK_SECRET_FILE", was)
        for path, body in tries:
            self.assertEqual(self.bot(path, body), self.NOT_THERE, path)
        self.assertEqual(self.bot("/v1/link/discords"), (200, {"ok": True, "linked": False}))
        # a file without a secret in it: logged once, for each content
        path = self.secret_file()
        for content in ("", "short", self.SECRET[:-1], self.SECRET.upper(), self.SECRET + "0", "\x00" * 64,
                        self.SECRET + "\n" + self.SECRET):
            with open(path, "w", encoding="utf-8") as f:
                f.write(content)
            os.utime(path, ns=(time.time_ns(), time.time_ns() + len(content)))
            with contextlib.redirect_stderr(io.StringIO()) as log:
                for route, body in tries:
                    self.assertEqual(self.bot(route, body), self.NOT_THERE, (content, route))
                self.assertEqual(app.link_secret(), None)
            self.assertEqual(log.getvalue().count("link: %s holds no secret (64 lowercase hex)\n" % path), 1, content)
        # the right file: a wrong secret, none, or one in another case are not it
        with open(path, "w", encoding="utf-8-sig", newline="") as f:     # as Notepad writes it, white space around
            f.write("  " + self.SECRET + "\r\n")
        for secret in ("", "x", self.SECRET[:-1] + "0", self.SECRET.upper(), self.SECRET + "0", "\u00e9" * 64):
            for route, body in tries:
                status, answer, _ = self.crew_call(route, body, headers=[("X-Bedrock-Bot", secret)] if secret else [])
                self.assertEqual((status, answer), self.NOT_THERE, (secret, route))
        self.assertEqual(self.crew_call("/v1/link/discords", headers=[("X-Bedrock-Bot", "x")])[:2],
                         (200, {"ok": True, "linked": False}))
        self.assertEqual(self.bot("/v1/link/codes", account)[0], 201)
        self.assertEqual(self.bot("/v1/link/discords"), (200, {"ok": True, "discords": []}))
        # the secret goes into no answer, the database or a log line
        with contextlib.redirect_stderr(io.StringIO()) as log:
            for route in ("/v1/link/discords", "/v1/health", "/v1/crews"):
                self.assertNotIn(self.SECRET.encode(), self.crew_call(route)[2])
            self.bot("/v1/link/rep", rep)
        self.assertNotIn(self.SECRET, log.getvalue())
        self.assertNotIn(self.SECRET.encode(), self.kept_bytes())
        # counted as what they are only with the secret
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["req:link-codes"], today["req:link-rep"], today["req:link-discords"]), (1, 1, 1))

    def test_bedrock_links_a_handle_with_a_code_once(self):
        self.secret_file()
        code = self.code_for(name="ravaxx")
        before = int(time.time())
        status, answer = self.link(code, "Ravaxx")
        self.assertEqual((status, answer), (200, {"ok": True, "handle": "Ravaxx", "discord": "ravaxx",
                                                  "rep": {"plus": 0, "minus": 0}}))
        # used once
        self.assertEqual(self.link(code), (404, {"ok": False, "error": "no such live code", "code": "code"}))
        # the state, asked by the handle in any case; the handle as Bedrock sent it
        for asked in ("Ravaxx", "ravaxx", "RAVAXX"):
            status, state = self.state(asked)
            self.assertEqual((status, sorted(state)), (200, ["discord", "handle", "linked", "ok", "recent", "rep",
                                                             "since"]))
            self.assertEqual((state["handle"], state["discord"], state["rep"], state["recent"], state["linked"]),
                             ("Ravaxx", "ravaxx", {"plus": 0, "minus": 0}, [], True))
            self.assertTrue(before <= state["since"] <= time.time())
        self.assertEqual(self.state("Nobody_here"), (200, {"ok": True, "linked": False}))
        for bad in ("ab", "Rav%20axx", "x" * 61, "Rav.axx", "%C3%A9t%C3%A9"):
            self.assertEqual(self.state(bad), (400, {"ok": False, "error": "handle is 3 to 60 characters of A-Z, a-z,"
                                                     " 0-9, _ and -", "code": "handle"}), bad)
        # the same account and handle again: 200 as well, and nothing new in the history
        again = self.code_for(name="ravaxx_new")
        self.assertEqual(self.link(again, "RAVAXX"), (200, {"ok": True, "handle": "Ravaxx", "discord": "ravaxx_new",
                                                            "rep": {"plus": 0, "minus": 0}}))
        self.assertEqual(self.links(), [("ravaxx", "Ravaxx", self.A, "ravaxx_new", 1)])
        # a code over its ten minutes
        late = self.code_for(account=self.B)
        db = sqlite3.connect(self.store.path)
        with db:
            db.execute("UPDATE link_codes SET until = ? WHERE discord_id = ?", (int(time.time()), self.B))
        db.close()
        self.assertEqual(self.link(late, "Someone")[0], 404)
        self.assertEqual(app.LINK_CODE_MINUTES, 10)
        # what does not fit, in the contract's order
        fresh = self.code_for(account=self.C)
        for i, (body, code) in enumerate((([fresh], "json"), ({"handle": "Third", "version": "5.0.0"}, "code"),
                           ({"code": fresh.lower(), "handle": "Third", "version": "5.0.0"}, "code"),
                           ({"code": fresh[:5], "handle": "Third", "version": "5.0.0"}, "code"),
                           ({"code": "K7QM40", "handle": "Third", "version": "5.0.0"}, "code"),
                           ({"code": fresh[:3] + "-" + fresh[3:], "handle": "Third", "version": "5.0.0"}, "code"),
                           ({"code": fresh, "version": "5.0.0"}, "handle"),
                           ({"code": fresh, "handle": "ab", "version": "5.0.0"}, "handle"),
                           ({"code": fresh, "handle": "Th ird", "version": "5.0.0"}, "handle"),
                           ({"code": fresh, "handle": "Third"}, "version"),
                           ({"code": fresh, "handle": "Third", "version": "five"}, "version"))):
            status, answer, _ = self.crew_call("/v1/link", body, address="198.51.100.%d" % (100 + i))
            self.assertEqual((status, answer["code"]), (400, code), body)
        self.assertEqual(self.crew_call("/v1/link", raw=b"{\"code\": ", address="198.51.100.200")[1]["code"], "json")
        self.assertEqual(self.crew_call("/v1/link", raw=b"{}", kind="text/plain")[:2],
                         (415, {"ok": False, "error": "send application/json", "code": "type"}))
        self.assertEqual(self.crew_call("/v1/link", raw=b" " * (4 * 1024 + 1))[:2],
                         (413, {"ok": False, "error": "too large", "code": "size"}))
        self.assertEqual(self.crew_call("/v1/link", raw=b" " * (4 * 1024 - 2) + b"{}", address="198.51.100.201")[1][
            "code"], "code")
        status, answer = self.raw_post("/v1/link", b"{}", length=None)
        self.assertEqual((status, answer), (411, {"ok": False, "error": "length required", "code": "length"}))
        # the code the refusals left alone still holds
        self.assertEqual(self.link(fresh, "Third", address="198.51.100.202")[0], 200)
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["req:link"] > 10, today["req:link-state"]), (True, 9))

    def raw_post(self, path, data, length):
        # a request as http.client sends it, with or without a Content-Length
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=10)
        try:
            connection.putrequest("POST", app.PREFIX + path)
            connection.putheader("Content-Type", "application/json")
            if length is not None:
                connection.putheader("Content-Length", str(length))
            connection.endheaders(data)
            answer = connection.getresponse()
            return answer.status, json.loads(answer.read().decode("utf-8"))
        finally:
            connection.close()

    def test_an_account_moves_to_a_new_handle_and_a_taken_handle_is_refused(self):
        self.secret_file()
        self.assertEqual(self.link(self.code_for(self.A, "first"), "Ravaxx")[0], 200)
        # A links another handle: it moves, and Ravaxx is free
        self.assertEqual(self.link(self.code_for(self.A, "first"), "Ravaxx_Alt")[1]["handle"], "Ravaxx_Alt")
        self.assertEqual(self.state("Ravaxx"), (200, {"ok": True, "linked": False}))
        self.assertEqual(self.state("ravaxx_alt")[1]["discord"], "first")
        # B is refused the handle A holds, in any case - and keeps its code for another
        code = self.code_for(self.B, "second")
        self.assertEqual(self.link(code, "RAVAXX_ALT"), (409, {"ok": False, "error": "the handle is linked to another"
                                                               " Discord account", "code": "taken"}))
        self.assertEqual(self.link(code, "Ravaxx")[1], {"ok": True, "handle": "Ravaxx", "discord": "second",
                                                        "rep": {"plus": 0, "minus": 0}})
        self.assertEqual(self.links(), [("ravaxx", "Ravaxx", self.A, "first", 0),
                                        ("ravaxx_alt", "Ravaxx_Alt", self.A, "first", 1),
                                        ("ravaxx", "Ravaxx", self.B, "second", 1)])
        # A unlinks itself; a moderator frees Ravaxx
        self.assertEqual(self.bot("/v1/link/unlink", {"discord_id": self.A}),
                         (200, {"ok": True, "handle": "Ravaxx_Alt", "discord_id": self.A}))
        self.assertEqual(self.bot("/v1/link/unlink", {"discord_id": self.A}),
                         (404, {"ok": False, "error": "nothing is linked there", "code": "none"}))
        self.assertEqual(self.bot("/v1/link/unlink", {"handle": "RAVAXX"}),
                         (200, {"ok": True, "handle": "Ravaxx", "discord_id": self.B}))
        self.assertEqual(self.bot("/v1/link/unlink", {"handle": "Ravaxx"})[1]["code"], "none")
        self.assertEqual(self.bot("/v1/link/unlink", {"handle": "Never_Linked"})[0], 404)
        self.assertEqual([row[4] for row in self.links()], [0, 0, 0])
        for body, code in (([], "json"), ({}, "json"), ({"discord_id": self.A, "handle": "Ravaxx"}, "json"),
                           ({"discord_id": "01"}, "discord_id"), ({"discord_id": 5}, "discord_id"),
                           ({"handle": "ab"}, "handle"), ({"handle": None}, "handle")):
            self.assertEqual(self.bot("/v1/link/unlink", body)[1]["code"], code, body)
        # every account linked now or ever, for the bot's hourly sync
        self.assertEqual(self.bot("/v1/link/discords"), (200, {"ok": True, "discords": [self.A, self.B]}))
        self.link(self.code_for(self.C, "third"), "Third")
        self.assertEqual(self.bot("/v1/link/discords")[1]["discords"], [self.A, self.B, self.C])

    def test_rep_is_kept_by_account_and_summed_over_a_handles_history(self):
        self.secret_file()
        t = int(time.time()) - 1000
        # an account Bedrock never saw: dropped, nothing stored
        self.assertEqual(self.rep(self.A, 3, 1, [self.vote(1, t)]), (200, {"ok": True, "kept": False}))
        self.assertNotIn(self.A.encode(), self.kept_bytes())
        # one with a live code: kept
        code = self.code_for(self.A, "first")
        self.assertEqual(self.rep(self.A, 3, 1, [self.vote(1, t + 3), self.vote(-1, t + 2, "Left us in the belt.",
                                                                                 "Grumpy"),
                                                 self.vote(1, t + 1)]), (200, {"ok": True, "kept": True}))
        self.assertEqual(self.link(code, "Ravaxx")[1]["rep"], {"plus": 3, "minus": 1})
        # Ravaxx goes to another account: the handle keeps the rep of both
        self.bot("/v1/link/unlink", {"discord_id": self.A})
        self.link(self.code_for(self.B, "second"), "Ravaxx")
        self.assertEqual(self.rep(self.B, 2, 0, [self.vote(1, t + 10, giver="Newest"), self.vote(1, t)]),
                         (200, {"ok": True, "kept": True}))
        state = self.state("Ravaxx")[1]
        self.assertEqual((state["discord"], state["rep"]), ("second", {"plus": 5, "minus": 1}))
        # the newest five over the whole history, newest first
        self.assertEqual([(v["at"], v["giver"]) for v in state["recent"]],
                         [(t + 10, "Newest"), (t + 3, "Some Giver"), (t + 2, "Grumpy"), (t + 1, "Some Giver"),
                          (t, "Some Giver")])
        self.assertEqual(state["recent"][2], {"value": -1, "reason": "Left us in the belt.", "giver": "Grumpy",
                                              "at": t + 2})
        self.rep(self.A, 3, 1, [self.vote(1, t + 3 + i) for i in range(5)])
        self.assertEqual([v["at"] for v in self.state("Ravaxx")[1]["recent"]], [t + 10, t + 7, t + 6, t + 5, t + 4])
        # an account pushed again replaces what it had; A still counts after it left
        self.rep(self.A, 4, 2, [])
        self.assertEqual(self.state("Ravaxx")[1]["rep"], {"plus": 6, "minus": 2})
        # a crew of the handle shows the sum, as the app's answer does
        self.post_crew(handle="RAVAXX")
        self.assertEqual(self.crew_call("/v1/crews")[1]["crews"][0]["rep"], {"plus": 6, "minus": 2})
        # the counts and votes the bot sends, checked
        good = self.vote(1, t)
        for body, code in (("x", "json"), ({"plus": 1, "minus": 0, "recent": []}, "discord_id"),
                           ({"discord_id": "1.5", "plus": 1, "minus": 0, "recent": []}, "discord_id"),
                           ({"discord_id": self.A, "plus": -1, "minus": 0, "recent": []}, "plus"),
                           ({"discord_id": self.A, "plus": "1", "minus": 0, "recent": []}, "plus"),
                           ({"discord_id": self.A, "plus": True, "minus": 0, "recent": []}, "plus"),
                           ({"discord_id": self.A, "plus": 1.5, "minus": 0, "recent": []}, "plus"),
                           ({"discord_id": self.A, "plus": 1, "recent": []}, "minus"),
                           ({"discord_id": self.A, "plus": 1, "minus": -2, "recent": []}, "minus"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": {}}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [good] * 6}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": ["x"]}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, value=2)]}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, value=True)]},
                            "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, value=1.0)]},
                            "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, reason="Too few")]},
                            "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, reason="x" * 201)]},
                            "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0,
                             "recent": [dict(good, reason="Two\nlines of it")]}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, giver="")]}, "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, giver="g" * 33)]},
                            "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, at="today")]},
                            "recent"),
                           ({"discord_id": self.A, "plus": 1, "minus": 0, "recent": [dict(good, at=-1)]}, "recent")):
            status, answer = self.bot("/v1/link/rep", body)
            self.assertEqual((status, answer["code"]), (400, code), body)
        # at the edges: 8 and 200 characters, a giver of 1 and 32, non-ASCII as UTF-8
        edge = [dict(good, reason="x" * 8, giver="\u00e9"), dict(good, reason="\u00e9" * 200, giver="g" * 32)]
        self.assertEqual(self.rep(self.C, 0, 0, edge), (200, {"ok": True, "kept": False}))
        self.assertEqual(self.rep(self.A, 1, 0, edge)[1]["kept"], True)
        self.assertEqual(app.LINK_RECENT, 5)

    def test_a_code_that_went_unused_takes_its_rep_with_it(self):
        self.secret_file()
        self.code_for(self.A)
        self.rep(self.A, 2, 0, [self.vote(1, int(time.time()))])
        self.store.prune(int(time.time()) + 601)
        db = sqlite3.connect(self.store.path)
        try:
            self.assertEqual([db.execute("SELECT COUNT(*) FROM %s" % table).fetchone()[0]
                              for table in ("link_codes", "link_rep", "links")], [0, 0, 0])
        finally:
            db.close()
        # ...while a linked account's rep stays, and the history with it
        self.link(self.code_for(self.B), "Ravaxx")
        self.rep(self.B, 2, 0)
        self.bot("/v1/link/unlink", {"discord_id": self.B})
        self.store.prune(int(time.time()) + 10 * 86400)
        self.link(self.code_for(self.C), "Ravaxx")
        self.assertEqual(self.state("Ravaxx")[1]["rep"], {"plus": 2, "minus": 0})

    def test_more_than_ten_link_tries_an_hour_from_one_address_are_limited(self):
        self.secret_file()
        code = self.code_for()
        for i in range(app.LINK_TRIES_PER_HOUR):
            body = {"code": "K7QM4P", "handle": "Ravaxx", "version": "5.0.0"} if i % 2 else [i]
            self.assertIn(self.crew_call("/v1/link", body, address="198.51.100.9")[0], (400, 404))
        # counted before the code is looked at: the right code is refused too
        self.assertEqual(self.link(code, address="198.51.100.9"),
                         (429, {"ok": False, "error": "too many tries, try again later", "code": "limited"}))
        self.assertEqual(self.link(code, address="198.51.100.10")[0], 200)
        self.assertEqual(app.LINK_TRIES_PER_HOUR, 10)
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["link:limited"], today["link:linked"]), (1, 1))

    def test_a_link_request_refused_for_its_form_is_answered_once_and_not_counted(self):
        self.secret_file()

        def raw(path, head, body):
            # every byte the service sends back, until it closes: one answer, not two
            with socket.create_connection(("127.0.0.1", self.server.server_address[1]), timeout=10) as s:
                s.sendall(("POST %s%s HTTP/1.1\r\nHost: x\r\n%s\r\n" % (app.PREFIX, path, head)).encode() + body)
                got = b""
                while True:
                    try:
                        piece = s.recv(65536)
                    except OSError:
                        break
                    if not piece:
                        break
                    got += piece
            return got
        for path, secret in (("/v1/link", ""), ("/v1/link/rep", "X-Bedrock-Bot: %s\r\n" % self.SECRET)):
            # the headers alone: the service refuses before it reads a body, and nothing is left unread
            for head, status in (("Content-Type: application/json\r\nContent-Length: 70000\r\n", b"413"),
                                 ("Content-Type: text/plain\r\nContent-Length: 2\r\n", b"415"),
                                 ("Content-Type: application/json\r\n", b"411")):
                got = raw(path, secret + head, b"")
                self.assertTrue(got.startswith(b"HTTP/1.0 " + status), (path, got[:60]))
                self.assertEqual(got.count(b"HTTP/1."), 1, (path, status, got))
        # ...and none of them counted against the tries of the hour
        for _ in range(app.LINK_TRIES_PER_HOUR + 1):
            self.assertEqual(self.crew_call("/v1/link", raw=b"{}", kind="text/plain")[0], 415)
        self.assertEqual(self.link(self.code_for())[0], 200)

    def test_the_log_names_no_handle_a_link_is_asked_for(self):
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.state("Secret_Handle")
            self.state("discords")
            self.state("x")
            self.until(lambda: log.getvalue().count("/v1/link/") >= 3)
        self.assertNotIn("Secret_Handle", log.getvalue())
        self.assertEqual(log.getvalue().count("GET /bedrock/api/v1/link/<handle> HTTP/1.1"), 2)
        self.assertIn("GET /bedrock/api/v1/link/discords HTTP/1.1", log.getvalue())

    def test_a_linked_crew_is_listed_with_the_linked_name_and_the_handles_rep(self):
        self.secret_file()
        crew = self.post_crew(handle="Ravaxx", discord="typed.name")[1]
        listed = self.crew_call("/v1/crews")[1]["crews"]
        self.assertEqual((listed[0]["linked"], listed[0]["discord"], "rep" in listed[0]), (False, "typed.name", False))
        self.link(self.code_for(self.A, "real_name"), "ravaxx")
        self.rep(self.A, 12, 1)
        listed = self.crew_call("/v1/crews")[1]["crews"]
        self.assertEqual(listed, [{"id": crew["id"], "handle": "Ravaxx", "discord": "real_name",
                                   "text": "MOLE run in the Keeger Belt, need 2 turret operators.", "ship": "Argo MOLE",
                                   "place": "Nyx - Keeger Belt", "tz": 60, "channel": "LIVE",
                                   "posted": listed[0]["posted"], "ends": crew["ends"], "linked": True,
                                   "rep": {"plus": 12, "minus": 1}, "name": "", "voice": ""}])
        # the linked name as sent is taken, and the list shows the linked one either way
        self.post_crew(address="198.51.100.5", handle="Other_One", discord="real_name")
        self.bot("/v1/link/unlink", {"discord_id": self.A})
        self.assertEqual([(c["handle"], c["linked"], c["discord"]) for c in self.crew_call("/v1/crews")[1]["crews"]],
                         [("Other_One", False, "real_name"), ("Ravaxx", False, "typed.name")])

    def test_test_crews_are_listed_to_test_requests_alone_and_out_of_the_day_counts(self):
        test = [("X-Bedrock-Test", "1")]
        real = self.post_crew(address="198.51.100.1")[1]
        status, made, _ = self.crew_call("/v1/crews", self.crew_body(handle="Tester"), address="198.51.100.2",
                                         headers=test)
        self.assertEqual((status, sorted(made)), (201, ["ends", "id", "ok", "token"]))
        self.assertEqual([c["id"] for c in self.crew_call("/v1/crews")[1]["crews"]], [real["id"]])
        for header in (("X-Bedrock-Test", "0"), ("X-Bedrock-Test", "yes")):
            self.assertEqual(len(self.crew_call("/v1/crews", headers=[header])[1]["crews"]), 1)
        listed = self.crew_call("/v1/crews", headers=test)[1]["crews"]
        self.assertEqual([(c["id"], c.get("test")) for c in listed], [(made["id"], True), (real["id"], None)])
        self.assertTrue(self.crew_rows()[made["id"]]["test"])
        # as any crew: alive, extend, report, remove - and one per install
        self.assertEqual(self.crew_do(made["id"], "alive", made["token"])[0], 200)
        self.assertEqual(self.crew_do(made["id"], "extend", made["token"])[0], 200)
        self.assertEqual(self.crew_do(made["id"], "report", address="192.0.2.1")[0], 200)
        self.assertEqual(self.crew_do(made["id"], "report", address="198.51.100.2")[0], 409)
        self.assertEqual(self.crew_do(made["id"], "remove", made["token"])[0], 200)
        second = self.crew_call("/v1/crews", self.crew_body(), address="198.51.100.1", headers=test)[1]
        self.assertEqual(self.crew_rows()[real["id"]]["ending"], "replaced")
        quiet = self.crew_call("/v1/crews", self.crew_body(), address="198.51.100.3", headers=test)[1]
        self.crew_set(quiet["id"], alive=int(time.time()) - app.CREW_ALIVE_GRACE - 5)
        for i in range(3):
            self.crew_do(second["id"], "report", address="192.0.2.%d" % (10 + i))
        self.assertEqual(self.crew_call("/v1/crews", headers=test)[1]["crews"], [])
        # the day counts have the one real crew, posted and replaced, and none of the test crews
        days = self.get("/v1/stats")[1]["crews"]["days"]
        self.assertEqual([(d["posted"], d["reported"], d["hidden"], d["removed"], d["ended"]) for d in days],
                         [(1, 0, 0, 1, 0)])
        hidden = self.get("/v1/stats")[1]["crews"]["hidden"]
        self.assertEqual([(c["id"], c["test"]) for c in hidden], [(second["id"], True)])

    def test_a_crews_table_from_before_the_test_crews_gets_its_column(self):
        path = os.path.join(self.folder.name, "old.db")
        db = sqlite3.connect(path)
        try:
            # the crews table as 4b58726 made it
            db.executescript(app.SCHEMA)
            db.execute("DROP TABLE crews")
            db.execute("CREATE TABLE crews (id TEXT PRIMARY KEY, token_hash TEXT NOT NULL, sender TEXT, posted INTEGER"
                       " NOT NULL, ends INTEGER NOT NULL, alive INTEGER NOT NULL, handle TEXT NOT NULL, discord TEXT NOT"
                       " NULL, text TEXT NOT NULL, ship TEXT NOT NULL, place TEXT NOT NULL, tz INTEGER NOT NULL, channel"
                       " TEXT NOT NULL, version TEXT NOT NULL, ended INTEGER, ending TEXT, hidden INTEGER, message TEXT,"
                       " mirror_failing INTEGER, mirror_tries INTEGER NOT NULL DEFAULT 0, mirror_next INTEGER,"
                       " mirror_gave_up INTEGER)")
            self.assertNotIn("test", [row[1] for row in db.execute("PRAGMA table_info(crews)")])
            db.execute("INSERT INTO crews (id, token_hash, posted, ends, alive, handle, discord, text, ship, place, tz,"
                       " channel, version) VALUES ('0123456789abcdef', 'x', 1, 2, 1, 'Ravaxx', 'r', 't', '', '', 0, '',"
                       " '3.1.0')")
            db.commit()
        finally:
            db.close()
        old = app.Store(path)
        self.assertEqual(old.crew_link("Ravaxx"), None)
        db = sqlite3.connect(path)
        try:
            self.assertEqual(db.execute("SELECT test FROM crews").fetchall(), [(0,)])
        finally:
            db.close()

    def test_the_mirror_posts_a_test_crew_to_the_test_channel_without_a_ping(self):
        fake = self.discord()
        mirror = app.CrewMirror(self.store, self.BOT, self.CHANNEL, self.ROLE, fake, test_channel=self.TEST_CHANNEL)
        crew = self.crew_call("/v1/crews", self.crew_body(channel="PTU"), headers=[("X-Bedrock-Test", "1")])[1]
        self.run_mirror(mirror)
        self.assertEqual([(r[0], r[1]) for r in fake.requests], [("POST", self.TESTS)])
        self.assertEqual(fake.requests[0][3], {
            "allowed_mentions": {"parse": [], "roles": []}, "nonce": crew["id"], "enforce_nonce": True,
            "embeds": [{"title": "Ravaxx is looking for crew",
                        "description": "MOLE run in the Keeger Belt, need 2 turret operators.", "color": 15643206,
                        "fields": [{"name": "Ship", "value": "Argo MOLE", "inline": True},
                                   {"name": "Where", "value": "Nyx \\- Keeger Belt", "inline": True},
                                   {"name": "Time zone", "value": "UTC+1", "inline": True},
                                   {"name": "Game", "value": "PTU", "inline": True},
                                   {"name": "Discord", "value": ".ravaxx", "inline": False}],
                        "footer": {"text": "From Bedrock \u00b7 test"}}]})
        # a real crew beside it pings and goes to #crew-finder
        real = self.post_crew(address="198.51.100.2")[1]
        self.run_mirror(mirror)
        self.assertEqual((fake.requests[1][1], fake.requests[1][3]["content"]), (self.POSTS, "<@&%s>" % self.ROLE))
        self.assertEqual(fake.requests[1][3]["embeds"][0]["footer"], {"text": "From Bedrock"})
        # removed: its post goes from the test channel
        self.crew_do(crew["id"], "remove", crew["token"])
        self.run_mirror(mirror)
        self.assertEqual((fake.requests[2][0], fake.requests[2][1]), ("DELETE", self.TESTS + "/" + fake.made[0]))
        # no test channel: a test crew is not posted, and its row goes as one without a post
        other = self.crew_call("/v1/crews", self.crew_body(), address="198.51.100.3",
                               headers=[("X-Bedrock-Test", "1")])[1]
        plain = self.mirror(fake)
        self.run_mirror(plain)
        self.assertEqual(len(fake.requests), 3)
        row = self.crew_rows()[other["id"]]
        self.assertEqual((row["message"], row["mirror_gave_up"] is not None), (None, True))
        self.assertEqual(self.crew_call("/v1/crews", headers=[("X-Bedrock-Test", "1")])[1]["crews"][0]["id"],
                         other["id"])
        self.crew_do(other["id"], "remove", other["token"])
        self.store.prune(int(time.time()) + 11 * 60)
        self.assertNotIn(other["id"], self.crew_rows())
        self.assertIn(real["id"], self.crew_rows())

    def test_the_mirror_runs_for_the_test_channel_alone_where_it_has_no_other(self):
        fake = self.discord()
        path = os.path.join(self.folder.name, "discord_bot_token")
        with open(path, "w", encoding="utf-8") as f:
            f.write(self.BOT)
        was = (app.DISCORD_TOKEN_FILE, app.CREW_DISCORD_CHANNEL, app.CREW_PING_ROLE, app.CREW_TEST_CHANNEL)
        for name, value in zip(("DISCORD_TOKEN_FILE", "CREW_DISCORD_CHANNEL", "CREW_PING_ROLE", "CREW_TEST_CHANNEL"),
                               was):
            self.addCleanup(setattr, app, name, value)
        self.assertEqual(was[3], "")
        app.DISCORD_TOKEN_FILE, app.CREW_DISCORD_CHANNEL, app.CREW_PING_ROLE = path, "", ""
        with contextlib.redirect_stdout(io.StringIO()) as said:
            app.CREW_TEST_CHANNEL = "#test"
            self.assertIsNone(app.crew_mirror(self.store, fake))
            app.CREW_TEST_CHANNEL = self.TEST_CHANNEL
            mirror = app.crew_mirror(self.store, fake)
        try:
            self.assertEqual(said.getvalue().splitlines(), [
                "bedrock-api: BEDROCK_CREW_TEST_CHANNEL is no channel id, so no test crew is posted",
                "bedrock-api: crews not mirrored to Discord, no channel (BEDROCK_CREW_CHANNEL)",
                "bedrock-api: crews not mirrored to Discord, no channel (BEDROCK_CREW_CHANNEL); test crews to channel"
                " 1578715522554404864, pinging nobody"])
            real = self.post_crew(address="198.51.100.1")[1]
            test = self.crew_call("/v1/crews", self.crew_body(), address="198.51.100.2",
                                  headers=[("X-Bedrock-Test", "1")])[1]
            self.until(lambda: self.crew_rows()[test["id"]]["message"] is not None)
            self.until(lambda: self.crew_rows()[real["id"]]["mirror_gave_up"] is not None)
            self.assertEqual([(r[0], r[1]) for r in fake.requests], [("POST", self.TESTS)])
        finally:
            mirror.stop()
            mirror.thread.join(5)
        # both channels: said in one line
        app.CREW_DISCORD_CHANNEL, app.CREW_PING_ROLE = self.CHANNEL, self.ROLE
        with contextlib.redirect_stdout(io.StringIO()) as said:
            both = app.crew_mirror(self.store, fake)
        both.stop()
        both.thread.join(5)
        self.assertEqual(said.getvalue(), "bedrock-api: crews mirrored to Discord, channel 1300000000000000077, pinging"
                                          " role 1300000000000000099; test crews to channel 1578715522554404864,"
                                          " pinging nobody\n")

    def test_a_linked_crews_post_names_the_account_with_a_check_and_its_rep(self):
        self.secret_file()
        fake = self.discord()
        mirror = self.mirror(fake)
        self.link(self.code_for(self.A, "real_name"), "Ravaxx")
        self.rep(self.A, 12, 1)
        crew = self.post_crew(channel="PTU", discord="real_name")[1]
        self.run_mirror(mirror)
        body = fake.requests[0][3]
        self.assertEqual((body["content"], body["allowed_mentions"]),
                         ("<@&%s>" % self.ROLE, {"parse": [], "roles": [self.ROLE]}))
        self.assertEqual(body["embeds"][0]["fields"], [
            {"name": "Ship", "value": "Argo MOLE", "inline": True},
            {"name": "Where", "value": "Nyx \\- Keeger Belt", "inline": True},
            {"name": "Time zone", "value": "UTC+1", "inline": True},
            {"name": "Game", "value": "PTU", "inline": True},
            {"name": "Rep", "value": "+12 \u22121", "inline": True},
            {"name": "Discord", "value": "<@1300000000000000501> \u2713", "inline": False}])
        # the post shows the rep of the moment it was made: it is not edited later
        self.rep(self.A, 13, 1)
        self.run_mirror(mirror)
        self.assertEqual(len(fake.requests), 1)
        # without a Game field, Rep comes after Time zone; with no rep at all, there is no Rep field
        row = dict(self.crew_rows()[crew["id"]], channel="LIVE")
        fields = app.crew_message(row, "", {"discord_id": self.A, "plus": 0, "minus": 3})["embeds"][0]["fields"]
        self.assertEqual([f["name"] for f in fields], ["Ship", "Where", "Time zone", "Rep", "Discord"])
        self.assertEqual(fields[3]["value"], "+0 \u22123")
        fields = app.crew_message(row, "", {"discord_id": self.A, "plus": 0, "minus": 0})["embeds"][0]["fields"]
        self.assertEqual([(f["name"], f["value"]) for f in fields][2:],
                         [("Time zone", "UTC+1"), ("Discord", "<@1300000000000000501> \u2713")])
        # a crew of a test request, linked, in the test channel: the check and the rep as well
        test_mirror = app.CrewMirror(self.store, self.BOT, self.CHANNEL, self.ROLE, fake,
                                     test_channel=self.TEST_CHANNEL)
        self.crew_call("/v1/crews", self.crew_body(), headers=[("X-Bedrock-Test", "1")])
        self.run_mirror(test_mirror)
        posted = [r for r in fake.requests if r[0] == "POST"][-1]
        self.assertEqual((posted[1], posted[3]["embeds"][0]["fields"][-2:], posted[3]["embeds"][0]["footer"]),
                         (self.TESTS, [{"name": "Rep", "value": "+13 \u22121", "inline": True},
                                       {"name": "Discord", "value": "<@1300000000000000501> \u2713", "inline": False}],
                          {"text": "From Bedrock \u00b7 test"}))

    # ---------------------------------------------------------------- the crew's name and its voice channel

    VOICE = "1300000000000000701"      # a voice channel's id, nobody's
    INVITE = "aB3dE5fG"                # ...and its invite's code

    def jobs(self):
        status, answer = self.bot("/v1/voice/jobs")
        self.assertEqual(status, 200, answer)
        return answer

    def voice(self, number, what, body=None, raw=None, kind="application/json"):
        return self.bot("/v1/voice/%s/%s" % (number, what), body, raw=raw, kind=kind)

    def made(self, number, channel=None, invite=None):
        return self.voice(number, "made", {"channel": channel or self.VOICE, "invite": invite or self.INVITE})

    def voice_rows(self):
        db = sqlite3.connect(self.store.path)
        db.row_factory = sqlite3.Row
        try:
            return {row["crew"]: row for row in db.execute("SELECT * FROM crew_voice ORDER BY rowid")}
        finally:
            db.close()

    def test_a_crew_has_a_name_checked_as_its_text_and_listed(self):
        crew = self.post_crew(name="  Keeger Belt \u2013 MOLE run \U0001f680 ")[1]
        self.assertEqual([(c["id"], c["name"], c["voice"]) for c in self.crew_call("/v1/crews")[1]["crews"]],
                         [(crew["id"], "Keeger Belt \u2013 MOLE run \U0001f680", "")])
        self.assertEqual(self.crew_rows()[crew["id"]]["name"], "Keeger Belt \u2013 MOLE run \U0001f680")
        # none, "" or null: no name - an older Bedrock sends none
        for i, name in enumerate((None, "", "missing")):
            body = self.crew_body(name=name)
            if name == "missing":
                del body["name"]
            status, answer, _ = self.crew_call("/v1/crews", body, address="198.51.100.%d" % (i + 1))
            self.assertEqual((status, self.crew_rows()[answer["id"]]["name"]), (201, ""), name)
        # 3 to 32 code points once trimmed, an emoji one of them
        def code(name):
            try:
                return app.validate_crew(self.crew_body(name=name))["name"]
            except app.Invalid as e:
                return "refused: " + e.code
        for name in ("abc", "x" * 32, "\U0001f680" * 32, "a b", " \tKeeger\n", "MOLE run, 2.5 SCU - Nyx"):
            self.assertEqual(code(name), name.strip(), name)
        for name, why in (("ab", "name"), ("x" * 33, "name"), ("   ", "name"), ("  ab  ", "name"), (5, "name"),
                          (["Keeger"], "name"), (True, "name"), ("Keeger\nBelt", "name"), ("Keeger\tBelt", "name"),
                          ("Kee\x00ger", "name"), ("Kee\x7fger", "name"), ("Kee\u2028ger", "name"),
                          ("join discord.gg/abc", "link"), ("see www.x", "link"), ("http://x", "link"),
                          ("mole.com run", "link")):
            self.assertEqual(code(name), "refused: " + why, name)
        # the operator's words, as in the text
        path = os.path.join(self.folder.name, "words.txt")
        with open(path, "w", encoding="utf-8") as f:
            f.write("scam\ngold seller\n")
        was, app.CREW_WORDS_FILE = app.CREW_WORDS_FILE, path
        try:
            self.assertEqual(code("Gold  Seller run"), "refused: words")
            self.assertEqual(code("SCAM"), "refused: words")
            self.assertEqual(code("scammers run"), "scammers run")
            # the name is checked before the text: the form has it above
            status, answer = self.post_crew(name="scam run", text="Also a scam.")
            self.assertEqual((status, answer), (400, {"ok": False, "error": "name holds a word that is not taken",
                                                      "code": "words"}))
        finally:
            app.CREW_WORDS_FILE = was
        status, answer = self.post_crew(name="ab")
        self.assertEqual((status, answer), (400, {"ok": False, "error": "name is 3 to 32 characters on one line",
                                                  "code": "name"}))
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["crews:rejected:name"], today["crews:rejected:words"]), (1, 1))

    def test_a_named_crews_post_has_the_name_as_its_title_and_who_looks_for_crew_above_it(self):
        fake = self.discord()
        self.post_crew(handle="Rav_axx-2", name="*Keeger* run: [2] <@1> @everyone")
        self.run_mirror(self.mirror(fake))
        embed = fake.requests[0][3]["embeds"][0]
        self.assertEqual((embed["author"], embed["title"]), ({"name": "Rav\\_axx\\-2 is looking for crew"},
                                                              "\\*Keeger\\* run\\: \\[2\\] \\<\\@1\\> \\@everyone"))
        self.assertEqual(sorted(embed), ["author", "color", "description", "fields", "footer", "title"])
        self.assertEqual(fake.requests[0][3]["allowed_mentions"], {"parse": [], "roles": [self.ROLE]})
        # without a name, as before: the title says who is looking for crew, and there is no author
        self.post_crew(address="198.51.100.2")
        self.run_mirror(self.mirror(fake))
        embed = fake.requests[1][3]["embeds"][0]
        self.assertEqual((embed["title"], "author" in embed), ("Ravaxx is looking for crew", False))

    def test_the_voice_routes_without_the_bots_secret_answer_as_routes_that_are_not_there(self):
        crew = self.post_crew(name="Keeger Belt run")[1]
        tries = [("/v1/voice/jobs", None), ("/v1/voice/%s/made" % crew["id"], {"channel": self.VOICE,
                                                                               "invite": self.INVITE}),
                 ("/v1/voice/%s/gone" % crew["id"], {"channel": self.VOICE})]
        was = app.LINK_SECRET_FILE
        app.LINK_SECRET_FILE = os.path.join(self.folder.name, "none")
        self.addCleanup(setattr, app, "LINK_SECRET_FILE", was)
        for path, body in tries:          # no file on the service
            self.assertEqual(self.bot(path, body), self.NOT_THERE, path)
        self.secret_file()
        for secret in ("x", self.SECRET.upper(), self.SECRET[:-1] + "0", self.SECRET + "0"):
            for path, body in tries:
                self.assertEqual(self.bot(path, body, secret=secret), self.NOT_THERE, (secret, path))
        for path, body in tries:          # none sent
            self.assertEqual(self.crew_call(path, body)[:2], self.NOT_THERE, path)
        self.assertEqual(self.voice_rows(), {})
        # with it they are there, and counted as what they are only then
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": []})
        self.assertEqual(self.made(crew["id"]), (200, {"ok": True}))
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["req:voice-jobs"], today["req:voice-made"], today.get("req:voice-gone")), (1, 1, None))
        self.assertGreaterEqual(today["req:other"], 18)
        # the poll's 200s stay out of the log; a refusal does not
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.jobs()
            self.bot("/v1/voice/jobs", secret="x")
        self.assertEqual(log.getvalue().count("/v1/voice/jobs"), 1)
        self.assertIn('"GET /bedrock/api/v1/voice/jobs HTTP/1.1" 404', log.getvalue())

    def test_the_bot_makes_a_channel_for_a_live_named_crew_of_a_linked_handle(self):
        self.secret_file()
        self.assertEqual((app.VOICE_LIVE_MOST, app.VOICE_TEST_MOST), (40, 10))
        # no name, or a handle not linked: no channel, and the crew works as before
        plain = self.post_crew(address="198.51.100.1")[1]
        self.link(self.code_for(self.A, "real_name"), "Ravaxx")
        unlinked = self.post_crew(address="198.51.100.2", handle="Nobody_Here", name="Unlinked run")[1]
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": []})
        crew = self.post_crew(address="198.51.100.3", name=" Keeger Belt run ")[1]
        self.assertEqual(self.jobs(), {"ok": True, "make": [{"crew": crew["id"], "name": "Keeger Belt run",
                                                             "owner": self.A, "test": False, "ends": crew["ends"]}],
                                       "end": []})
        t = int(time.time())
        self.assertEqual(self.made(crew["id"]), (200, {"ok": True}))
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": []})
        row = self.voice_rows()[crew["id"]]
        self.assertEqual((row["channel"], row["invite"], row["owner"], row["test"], row["edited"]),
                         (self.VOICE, self.INVITE, self.A, 0, None))
        self.assertTrue(t <= row["made"] <= time.time() + 1)
        listed = {c["id"]: c for c in self.crew_call("/v1/crews")[1]["crews"]}
        self.assertEqual({number: c["voice"] for number, c in listed.items()},
                         {crew["id"]: "https://discord.gg/aB3dE5fG", plain["id"]: "", unlinked["id"]: ""})
        self.assertEqual((listed[crew["id"]]["name"], listed[crew["id"]]["linked"]), ("Keeger Belt run", True))
        # the same channel again - an answer that was lost - is kept as it is; another one is not
        self.assertEqual(self.made(crew["id"], invite="other99"), (200, {"ok": True}))
        self.assertEqual(self.voice_rows()[crew["id"]]["invite"], self.INVITE)
        self.assertEqual(self.made(crew["id"], "1300000000000000702"),
                         (409, {"ok": False, "error": "the crew has a channel already", "code": "made"}))
        # its channel for another crew: not that crew's
        other = self.post_crew(address="198.51.100.4", name="Other run")[1]
        self.assertEqual(self.made(other["id"]),
                         (400, {"ok": False, "error": "the channel is another crew's", "code": "channel"}))
        # a crew that is not live, or no crew: 404 gone
        gone = (404, {"ok": False, "error": "no such live crew", "code": "gone"})
        self.crew_do(unlinked["id"], "remove", unlinked["token"], address="198.51.100.2")
        for number in (unlinked["id"], "0123456789abcdef", "x" * 16, "0123456789ABCDEF"):
            self.assertEqual(self.made(number, "1300000000000000703"), gone, number)
        # bodies that do not fit
        for body, why in (([], "json"), ("x", "json"), (None, "json"), ({}, "channel"),
                          ({"channel": "0130", "invite": "abc"}, "channel"),
                          ({"channel": 1300000000000000703, "invite": "abc"}, "channel"),
                          ({"channel": "1" * 21, "invite": "abc"}, "channel"),
                          ({"channel": "1300000000000000703"}, "invite"),
                          ({"channel": "1300000000000000703", "invite": "a"}, "invite"),
                          ({"channel": "1300000000000000703", "invite": "ab/cd"}, "invite"),
                          ({"channel": "1300000000000000703", "invite": "x" * 33}, "invite"),
                          ({"channel": "1300000000000000703", "invite": 12345}, "invite")):
            status, answer = self.voice(other["id"], "made", raw=json.dumps(body).encode())
            self.assertEqual((status, answer["code"]), (400, why), body)
        self.assertEqual(self.voice(other["id"], "made", raw=b"{")[1]["code"], "json")
        self.assertEqual(self.voice(other["id"], "made", raw=b"{}", kind="text/plain")[:2],
                         (415, {"ok": False, "error": "send application/json", "code": "type"}))
        self.assertEqual(self.voice(other["id"], "made", raw=b" " * 4097)[:2],
                         (413, {"ok": False, "error": "too large", "code": "size"}))
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=10)
        try:
            connection.putrequest("POST", app.PREFIX + "/v1/voice/%s/made" % other["id"])
            connection.putheader("Content-Type", "application/json")
            connection.putheader("X-Bedrock-Bot", self.SECRET)
            connection.endheaders(b"{}")
            answer = connection.getresponse()
            self.assertEqual((answer.status, json.loads(answer.read().decode("utf-8"))),
                             (411, {"ok": False, "error": "length required", "code": "length"}))
        finally:
            connection.close()
        self.assertEqual(self.made(other["id"], "1300000000000000703", "Inv-1"), (200, {"ok": True}))
        self.assertEqual([j["crew"] for j in self.jobs()["make"]], [])

    def test_a_crew_whose_handle_is_linked_after_its_post_gets_its_channel(self):
        self.secret_file()
        crew = self.post_crew(name="Keeger Belt run")[1]
        self.assertEqual(self.jobs()["make"], [])
        self.link(self.code_for(self.B, "late_one"), "Ravaxx")
        self.assertEqual(self.jobs()["make"], [{"crew": crew["id"], "name": "Keeger Belt run", "owner": self.B,
                                                "test": False, "ends": crew["ends"]}])
        # unlinked before it was made: none
        self.assertEqual(self.bot("/v1/link/unlink", {"discord_id": self.B})[0], 200)
        self.assertEqual(self.jobs()["make"], [])
        # linked to another account (the handle in another case): that one owns it
        self.link(self.code_for(self.A, "other_one"), "RAVAXX")
        self.assertEqual([(j["crew"], j["owner"]) for j in self.jobs()["make"]], [(crew["id"], self.A)])
        self.assertEqual(self.made(crew["id"]), (200, {"ok": True}))
        self.assertEqual(self.voice_rows()[crew["id"]]["owner"], self.A)
        # unlinked once it is made: the channel stays with its crew
        self.assertEqual(self.bot("/v1/link/unlink", {"discord_id": self.A})[0], 200)
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": []})
        self.assertEqual(self.crew_call("/v1/crews")[1]["crews"][0]["voice"], "https://discord.gg/" + self.INVITE)

    def test_a_crews_channel_is_an_end_job_once_the_crew_is_not_live_until_the_bot_says_it_is_gone(self):
        self.secret_file()
        self.link(self.code_for(self.A), "Ravaxx")
        hows = ("removed", "replaced", "hidden", "dropped", "quiet", "hours", "live")
        crews = {}
        for i, how in enumerate(hows):
            crews[how] = self.post_crew(address="198.51.100.%d" % i, name="Run %d" % i)[1]
            self.assertEqual(self.made(crews[how]["id"], "13000000000000008%02d" % i, "inv%d" % i), (200, {"ok": True}))
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": []})
        self.crew_do(crews["removed"]["id"], "remove", crews["removed"]["token"], address="198.51.100.0")
        new = self.post_crew(address="198.51.100.1", name="The same sender, again")[1]
        for i in range(3):
            self.crew_do(crews["hidden"]["id"], "report", address="192.0.2.%d" % i)
        self.crew_do(crews["dropped"]["id"], "drop", address=None)
        t = int(time.time())
        self.crew_set(crews["quiet"]["id"], alive=t - app.CREW_ALIVE_GRACE - 1)
        self.crew_set(crews["hours"]["id"], ends=t - 1)                  # its 3 h up, as a row from before 05.12.
        jobs = self.jobs()
        self.assertEqual(jobs["end"], [{"crew": crews[how]["id"], "channel": "13000000000000008%02d" % i}
                                       for i, how in enumerate(hows[:5])])
        self.assertEqual([j["crew"] for j in jobs["make"]], [new["id"]])
        # the list shows none of them; the live ones keep their invites
        self.assertEqual({c["id"]: c["voice"] for c in self.crew_call("/v1/crews")[1]["crews"]},
                         {new["id"]: "", crews["hours"]["id"]: "https://discord.gg/inv5",
                          crews["live"]["id"]: "https://discord.gg/inv6"})
        # a crew's row may go before its channel: the end job stays until the bot says it is gone
        self.crew_set(crews["removed"]["id"], ended=t - app.CREW_KEEP_MINUTES * 60 - 1)
        self.store.prune(t)
        self.assertNotIn(crews["removed"]["id"], self.crew_rows())
        self.assertEqual(self.jobs()["end"], jobs["end"])
        none = (404, {"ok": False, "error": "no such channel known", "code": "none"})
        self.assertEqual(self.voice(crews["removed"]["id"], "gone", {"channel": "1300000000000000800"}), (200, {"ok": True}))
        self.assertEqual(self.voice(crews["removed"]["id"], "gone", {"channel": "1300000000000000800"}), none)
        self.assertEqual(self.voice(crews["hours"]["id"], "gone", {"channel": "1300000000000000800"}), none)
        self.assertEqual(self.voice("x" * 16, "gone", {"channel": "1300000000000000804"}), none)
        self.assertEqual(self.voice(crews["hours"]["id"], "gone", {})[1]["code"], "channel")
        self.assertEqual(self.voice(crews["hours"]["id"], "gone", [])[1]["code"], "json")
        self.assertEqual(self.voice(crews["hours"]["id"], "gone", raw=b"{}", kind="text/plain")[0], 415)
        for i, how in enumerate(hows[1:5], 1):
            self.assertEqual(self.voice(crews[how]["id"], "gone", {"channel": "13000000000000008%02d" % i}),
                             (200, {"ok": True}), how)
        self.assertEqual(self.jobs()["end"], [])
        # a live crew's channel the bot found gone (deleted by hand): forgotten, and the crew gets another
        self.assertEqual(self.voice(crews["live"]["id"], "gone", {"channel": "1300000000000000806"}), (200, {"ok": True}))
        self.assertEqual([j["crew"] for j in self.jobs()["make"]], [crews["live"]["id"], new["id"]])
        today = self.get("/v1/stats")[1]["counters"][app.utc_day(time.time())]
        self.assertEqual((today["voice:made"], today["voice:gone"]), (7, 6))

    def test_channels_have_caps_and_a_crew_beyond_gets_one_when_a_place_frees_up(self):
        self.secret_file()
        now = int(time.time())
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                for i in range(52):
                    db.execute("INSERT INTO links (handle_key, handle, discord_id, discord_name, since)"
                               " VALUES (?, ?, ?, ?, ?)", ("pilot_%02d" % i, "Pilot_%02d" % i,
                                                           "13000000000000009%02d" % i, "pilot%02d" % i, now))
        finally:
            db.close()
        # 41 real crews and 11 test crews, each with a name and its handle linked
        ids = [self.store.add_crew(app.validate_crew(self.crew_body(handle="Pilot_%02d" % i, name="Run %02d" % i)),
                                   now, ["sender-%d" % i], lambda: True, test=i >= 41)["id"] for i in range(52)]
        jobs = self.jobs()["make"]
        self.assertEqual([j["crew"] for j in jobs if not j["test"]], ids[:40])
        self.assertEqual([j["crew"] for j in jobs if j["test"]], ids[41:51])
        self.assertEqual(jobs[0], {"crew": ids[0], "name": "Run 00", "owner": "1300000000000000900", "test": False,
                                   "ends": now + app.CREW_ALIVE_GRACE})
        for i in list(range(40)) + list(range(41, 51)):
            self.assertEqual(self.made(ids[i], "13000000000000010%02d" % i, "inv%02d" % i), (200, {"ok": True}), i)
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": []})
        # a crew ends: while its channel is there, the place is not free
        self.assertTrue(self.store.drop_crew(ids[0], now))
        self.assertEqual(self.jobs(), {"ok": True, "make": [], "end": [{"crew": ids[0],
                                                                        "channel": "1300000000000001000"}]})
        self.assertEqual(self.voice(ids[0], "gone", {"channel": "1300000000000001000"})[0], 200)
        self.assertEqual([j["crew"] for j in self.jobs()["make"]], [ids[40]])
        # the test crews' places are their own
        self.assertTrue(self.store.drop_crew(ids[41], now))
        self.assertEqual(self.voice(ids[41], "gone", {"channel": "1300000000000001041"})[0], 200)
        self.assertEqual([(j["crew"], j["test"]) for j in self.jobs()["make"]], [(ids[40], False), (ids[51], True)])

    def test_a_test_crews_channel_is_a_test_one_and_listed_to_test_requests_alone(self):
        self.secret_file()
        self.link(self.code_for(self.A), "Ravaxx")
        test = self.crew_call("/v1/crews", self.crew_body(name="Test run"), headers=[("X-Bedrock-Test", "1")])[1]
        real = self.post_crew(address="198.51.100.9", name="Real run")[1]
        self.assertEqual([(j["crew"], j["name"], j["test"]) for j in self.jobs()["make"]],
                         [(test["id"], "Test run", True), (real["id"], "Real run", False)])
        self.assertEqual(self.made(test["id"], "1300000000000000711", "testinv"), (200, {"ok": True}))
        self.assertEqual(self.made(real["id"], "1300000000000000712", "realinv"), (200, {"ok": True}))
        self.assertEqual([(r["test"], r["channel"]) for r in self.voice_rows().values()],
                         [(1, "1300000000000000711"), (0, "1300000000000000712")])
        self.assertEqual([c["voice"] for c in self.crew_call("/v1/crews")[1]["crews"]],
                         ["https://discord.gg/realinv"])
        self.assertEqual([(c["voice"], c.get("test", False)) for c in self.crew_call(
            "/v1/crews", headers=[("X-Bedrock-Test", "1")])[1]["crews"]],
                         [("https://discord.gg/realinv", False), ("https://discord.gg/testinv", True)])

    def test_the_mirror_names_a_crews_channel_in_its_post_once_and_changes_nothing_else(self):
        self.secret_file()
        fake = self.discord()
        mirror = self.mirror(fake)
        self.link(self.code_for(self.A, "real_name"), "Ravaxx")
        self.rep(self.A, 12, 1)
        crew = self.post_crew(name="Keeger Belt run", channel="PTU", discord="real_name")[1]
        self.run_mirror(mirror)
        posted = fake.requests[0][3]["embeds"][0]
        message = self.crew_rows()[crew["id"]]["message"]
        self.assertEqual(json.loads(self.crew_rows()[crew["id"]]["post_embed"]), posted)
        # the rep moves on before the channel is made: the post keeps the rep it was made with
        self.rep(self.A, 20, 0)
        self.run_mirror(mirror)
        self.assertEqual(len(fake.requests), 1)
        self.assertEqual(self.made(crew["id"]), (200, {"ok": True}))
        self.run_mirror(mirror)
        self.assertEqual(len(fake.requests), 2)
        method, url, headers, body, timeout = fake.requests[1]
        self.assertEqual((method, url, timeout), ("PATCH", self.POSTS + "/" + message, 15))
        self.assertEqual(headers, {"Authorization": "Bot " + self.BOT, "Content-type": "application/json",
                                   "User-agent": "DiscordBot (https://the-forsaken.org/bedrock, 1)"})
        self.assertEqual([f["name"] for f in posted["fields"]], ["Ship", "Where", "Time zone", "Game", "Rep", "Discord"])
        self.assertEqual(body, {"embeds": [dict(posted, fields=posted["fields"] + [
            {"name": "Voice", "value": "<#1300000000000000701>", "inline": False}])]})
        self.assertEqual(body["embeds"][0]["fields"][4]["value"], "+12 \u22121")
        self.assertIsNotNone(self.voice_rows()[crew["id"]]["edited"])
        # once
        self.run_mirror(mirror)
        self.assertEqual(len(fake.requests), 2)
        # the field goes after Discord, wherever that stands; one already there is not doubled
        embed = {"title": "t", "fields": [{"name": "Discord", "value": "x", "inline": False},
                                          {"name": "Other", "value": "y", "inline": True},
                                          {"name": "Voice", "value": "<#1>", "inline": False}]}
        self.assertEqual([(f["name"], f["value"]) for f in app.crew_voice_embed(embed, "42")["fields"]],
                         [("Discord", "x"), ("Voice", "<#42>"), ("Other", "y")])
        self.assertEqual(len(embed["fields"]), 3)
        # a post from before the service kept its embed: made again, with the field
        self.crew_set(crew["id"], post_embed=None)
        db = sqlite3.connect(self.store.path)
        try:
            with db:
                db.execute("UPDATE crew_voice SET edited = NULL")
        finally:
            db.close()
        self.run_mirror(mirror)
        again = fake.requests[2][3]["embeds"][0]
        self.assertEqual([f["name"] for f in again["fields"]][-2:], ["Discord", "Voice"])
        self.assertEqual(again["fields"][4]["value"], "+20 \u22120")
        # the crew ends: its post goes as ever
        self.crew_do(crew["id"], "remove", crew["token"])
        self.run_mirror(mirror)
        self.assertEqual([r[0] for r in fake.requests], ["POST", "PATCH", "PATCH", "DELETE"])

    def test_the_edit_leaves_a_post_that_is_gone_alone_and_waits_for_a_post_to_come(self):
        self.secret_file()
        self.link(self.code_for(self.A), "Ravaxx")
        fake = self.discord()
        mirror = self.mirror(fake)
        first = self.post_crew(address="198.51.100.1", name="First run")[1]
        self.run_mirror(mirror)
        # the post is gone (deleted by hand): 404, and left alone
        fake.answers.append((404, {"message": "Unknown Message", "code": 10008}))
        self.made(first["id"])
        self.run_mirror(mirror)
        self.run_mirror(mirror)
        self.assertEqual([r[0] for r in fake.requests], ["POST", "PATCH"])
        self.assertIsNotNone(self.voice_rows()[first["id"]]["edited"])
        # made before its post was there: the post first, then the edit
        t = time.time()
        second = self.post_crew(address="198.51.100.2", name="Second run")[1]
        fake.answers.append((500, {"message": "oops"}))
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(mirror.step(t), 1)
        self.made(second["id"], "1300000000000000702")
        self.run_mirror(mirror, t + 5)
        self.assertEqual([(r[0], r[1]) for r in fake.requests[2:]],
                         [("POST", self.POSTS), ("POST", self.POSTS),
                          ("PATCH", self.POSTS + "/" + self.crew_rows()[second["id"]]["message"])])
        # a crew that ends before its edit: its post goes, and nothing is edited
        third = self.post_crew(address="198.51.100.3", name="Third run")[1]
        self.run_mirror(mirror, t + 10)
        self.made(third["id"], "1300000000000000703")
        self.crew_do(third["id"], "remove", third["token"], address="198.51.100.3")
        self.run_mirror(mirror, t + 20)
        self.assertEqual([r[0] for r in fake.requests[5:]], ["POST", "DELETE"])
        self.assertIsNone(self.voice_rows()[third["id"]]["edited"])
        # a test crew's edit goes to the test channel; with no channel for it now, it is left alone
        test_mirror = app.CrewMirror(self.store, self.BOT, self.CHANNEL, self.ROLE, fake, test_channel=self.TEST_CHANNEL)
        test = self.crew_call("/v1/crews", self.crew_body(name="Test run"), address="198.51.100.4",
                              headers=[("X-Bedrock-Test", "1")])[1]
        self.run_mirror(test_mirror, t + 30)
        self.made(test["id"], "1300000000000000704")
        self.run_mirror(test_mirror, t + 31)
        self.assertEqual([(r[0], r[1].rsplit("/", 1)[0]) for r in fake.requests[7:]],
                         [("POST", self.TESTS.rsplit("/", 1)[0]), ("PATCH", self.TESTS)])
        fourth = self.crew_call("/v1/crews", self.crew_body(name="Fourth run"), address="198.51.100.5",
                                headers=[("X-Bedrock-Test", "1")])[1]
        self.run_mirror(test_mirror, t + 40)
        self.made(fourth["id"], "1300000000000000705")
        self.run_mirror(self.mirror(fake), t + 41)     # a mirror with no test channel
        self.assertEqual(len(fake.requests), 10)
        self.assertIsNotNone(self.voice_rows()[fourth["id"]]["edited"])

    def test_the_edit_waits_and_backs_off_as_the_post_does_and_is_given_up_after_a_day(self):
        self.secret_file()
        self.link(self.code_for(self.A), "Ravaxx")
        fake = self.discord()
        mirror = self.mirror(fake)
        crew = self.post_crew(name="Keeger Belt run")[1]
        t = time.time()
        self.run_mirror(mirror, t)
        self.made(crew["id"])
        fake.answers += [(429, {"message": "You are being rate limited.", "retry_after": 2.5, "global": False}),
                         (502, b"<html>bad gateway</html>"), urllib.error.URLError("no route")]
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(mirror.step(t), 2.5)
            self.assertEqual(mirror.step(t + 1), 1.5)
            self.assertEqual(mirror.step(t + 2.5), 1)
            self.assertEqual(mirror.step(t + 3.5), 2)
            self.assertEqual(mirror.step(t + 5.5), 0)
        self.assertEqual([r[0] for r in fake.requests], ["POST", "PATCH", "PATCH", "PATCH", "PATCH"])
        message = self.crew_rows()[crew["id"]]["message"]
        self.assertIn("crew mirror: the edit of crew %s's post, message %s, for its voice channel, failed: HTTP 502;"
                      " again in 1 s\n" % (crew["id"], message), log.getvalue())
        self.assertNotIn(self.BOT, log.getvalue())
        self.assertIsNotNone(self.voice_rows()[crew["id"]]["edited"])
        # failing for a day: given up, and done
        second = self.post_crew(address="198.51.100.2", name="Second run")[1]
        self.made(second["id"], "1300000000000000702")
        now = int(t)
        self.assertEqual([self.store.voice_edit_failed(second["id"], now + s) for s in (0, 1, 3)], [1, 2, 4])
        self.assertIsNone(self.voice_rows()[second["id"]]["edited"])
        self.assertIsNone(self.store.voice_edit_failed(second["id"], now + app.CREW_MIRROR_GIVE_UP))
        self.assertEqual(self.voice_rows()[second["id"]]["edited"], now + app.CREW_MIRROR_GIVE_UP)
        self.assertIsNone(self.store.voice_edit_failed("0123456789abcdef", now))

    def test_a_crews_table_from_before_the_names_gets_its_columns(self):
        path = os.path.join(self.folder.name, "old.db")
        db = sqlite3.connect(path)
        try:
            # the crews table as 0c357e6 made it, and no voice table
            db.executescript(app.SCHEMA)
            db.execute("DROP TABLE crews")
            db.execute("DROP TABLE crew_voice")
            db.execute("CREATE TABLE crews (id TEXT PRIMARY KEY, token_hash TEXT NOT NULL, sender TEXT, posted INTEGER"
                       " NOT NULL, ends INTEGER NOT NULL, alive INTEGER NOT NULL, handle TEXT NOT NULL, discord TEXT NOT"
                       " NULL, text TEXT NOT NULL, ship TEXT NOT NULL, place TEXT NOT NULL, tz INTEGER NOT NULL, channel"
                       " TEXT NOT NULL, version TEXT NOT NULL, ended INTEGER, ending TEXT, hidden INTEGER, message TEXT,"
                       " mirror_failing INTEGER, mirror_tries INTEGER NOT NULL DEFAULT 0, mirror_next INTEGER,"
                       " mirror_gave_up INTEGER, test INTEGER NOT NULL DEFAULT 0)")
            db.execute("INSERT INTO crews (id, token_hash, posted, ends, alive, handle, discord, text, ship, place, tz,"
                       " channel, version, message) VALUES ('0123456789abcdef', 'x', 1, 2, 1, 'Ravaxx', 'r', 't', '', '',"
                       " 0, '', '3.1.0', '1300000000000001234')")
            db.commit()
        finally:
            db.close()
        old = app.Store(path)
        self.assertEqual(old.voice_jobs(10), {"make": [], "end": []})
        db = sqlite3.connect(path)
        try:
            self.assertEqual(db.execute("SELECT name, post_embed, test FROM crews").fetchall(), [("", None, 0)])
            self.assertEqual(db.execute("SELECT COUNT(*) FROM crew_voice").fetchone(), (0,))
        finally:
            db.close()


class FakeAnswer(io.BytesIO):
    """An answer as urllib's opener gives it"""

    def __init__(self, status, headers, data):
        super().__init__(data)
        self.status, self.headers = status, headers


class FakeDiscord:
    """Discord's API as the crew mirror meets it, and never the real one:
    each request kept as (method, url, headers, JSON body, timeout), and
    answered in turn by what `answers` holds - (status, JSON or bytes or
    None[, headers]), or an exception to raise - and past them, a post with
    a new message id, a deletion with 204. While `gate` is clear, an answer
    waits for it."""

    def __init__(self, *answers):
        self.answers = list(answers)
        self.requests = []
        self.made = []                  # the ids of the posts made
        self.gate = threading.Event()
        self.gate.set()

    def __call__(self, request, timeout=None):
        body = json.loads(request.data.decode("utf-8")) if request.data else None
        self.requests.append((request.get_method(), request.full_url, dict(request.header_items()), body, timeout))
        self.gate.wait(10)
        answer = self.answers.pop(0) if self.answers else None
        if isinstance(answer, BaseException):
            raise answer
        if answer is None and request.get_method() == "POST":
            self.made.append(str(1300000000000001000 + len(self.made)))
            answer = (200, {"id": self.made[-1], "channel_id": "1300000000000000077", "type": 0})
        elif answer is None:
            answer = (204, None)
        status, payload = answer[:2]
        headers = http.client.HTTPMessage()
        for name, value in (answer[2] if len(answer) > 2 else {}).items():
            headers[name] = value
        data = payload if isinstance(payload, bytes) else b"" if payload is None else json.dumps(payload).encode()
        if status >= 300:
            raise urllib.error.HTTPError(request.full_url, status, "fake", headers, io.BytesIO(data))
        return FakeAnswer(status, headers, data)


if __name__ == "__main__":
    unittest.main()
