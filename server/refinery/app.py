#!/usr/bin/env python3
"""Bedrock's refinery observations.

Bedrock reads a refinery terminal while the player stands at it: the
station's workload ("Current capacity 106 %" and the line under it) and,
when a work order is set up, the quote - method, materials, cost and
processing time. The game sets cost and time by that workload, and only
the terminal shows it. Players who agreed send what their Bedrock read
here, and every Bedrock can ask how busy each refinery is and what it
quoted.

Nothing of the player is kept: no name, no account, no address. Senders
are told apart by a token made of the address with a salt that lives in
memory for a day; readings lose it after two days. The log has the
request line and the answer only. Requests are counted by the hour and
the day - what was asked for, the Bedrock version and platform the
User-Agent names, and how many installs asked that day, told apart by the
number Bedrock sends since 2.6.7 (X-Bedrock-Install) or else the address,
salted like the token and in memory only - never by who.

Since anyone can send anything, nothing sent is taken on its word:
  - a reading has to look like what a terminal shows (validate)
  - and fit what the game does: a workload level only at the capacities
    other senders saw it at, a quote's yield, cost and time against
    Bedrock's refining model (judge)
  - a station's state is its newest reading, confirmed once another sender
    saw the same in the last hours, and outvoted where two or more senders
    agree on something else (consensus)
  - one sender reports a station a few times an hour at most
  - an install that sends too many readings that do not fit is held back
    for ten minutes - by its number and by its address, as a number is
    easily made up
  - what slipped through can be found and taken out (--purge, --stats)

Bedrock also sends the rocks a player scanned - what the mining scan panel
printed and the rock's composition - unless sharing is turned off in its
Settings. They are kept to work out rock sizes, densities and the game's
resistance and instability, grouped by a random number Bedrock makes at
each start and with nothing of the player. A rock whose figures do not fit
together is kept but marked (judge_rock), and each says which of its
sender's rocks of the day it was, so that no one sender outweighs the rest;
only the operator gets them out.

Bedrock's Feedback page sends what a player wrote there for the developer:
the message, a name where the player gave one, and with them the install's
number, the versions of Bedrock and the game, and the platform. That is kept
- the one place a name or an install's number is stored, never the address -
and it is no reading: what does not fit the format holds nobody back. A few
an hour from one address, and only the operator gets them out. A bug report
may send the player's debug folder after it, as a zip: kept beside the
database, looked at without unpacking, and gone after 90 days.

Bedrock's Community page lists the players looking for crew: each puts up
a short note - the in-game handle, the Discord name, a line of text, the
ship, the place and the time zone - that lives as long as its Bedrock
runs. One per sender, no address kept with it, a few an hour from one
address; reports from three players hide one,
and the operator can take any down. Where the service has a Discord bot's
token, each crew is posted to Discord's #crew-finder too, and its post is
deleted once the crew ends.

A player can link their Discord account to their in-game handle with a code
from Bedrock's Discord bot (/link), entered on the Community page; the bot
pushes each linked account's rep here, and a crew of a linked handle shows
the account and the handle's rep. Kept: the links made, each account's
counts and newest votes, and of a code only its sha256 - no address.

Standard library only, SQLite beside it. See README.md.
"""

import argparse
import collections
import csv
import datetime
import hashlib
import hmac
import io
import json
import os
import re
import secrets
import sqlite3
import statistics
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

API_VERSION = 1
HERE = os.path.dirname(os.path.abspath(__file__))
PREFIX = os.environ.get("BEDROCK_API_PREFIX", "/bedrock/api").rstrip("/")
DB_PATH = os.environ.get("BEDROCK_API_DB", "/data/refinery.db")
PORT = int(os.environ.get("BEDROCK_API_PORT", "8080"))
POSTS_PER_HOUR = int(os.environ.get("BEDROCK_API_POSTS_PER_HOUR", "120"))          # from one address
POSTS_PER_HOUR_ALL = int(os.environ.get("BEDROCK_API_POSTS_PER_HOUR_ALL", "20000"))  # from everyone
ROCK_POSTS_PER_HOUR = int(os.environ.get("BEDROCK_API_ROCK_POSTS_PER_HOUR", "60"))  # batches of rocks, from one address
ROCK_POSTS_PER_HOUR_ALL = int(os.environ.get("BEDROCK_API_ROCK_POSTS_PER_HOUR_ALL", "20000"))  # ...from everyone
# ...and the rocks in them. A player mining hard scans about 100 rocks in an
# hour (99 at most in an hour of Bedrock's own rock logs, September to
# November 2026); three times that leaves room for a few players behind one
# address, and holds one sender to what a few players send.
ROCKS_PER_HOUR = int(os.environ.get("BEDROCK_API_ROCKS_PER_HOUR", "300"))
ROCKS_PER_HOUR_ALL = int(os.environ.get("BEDROCK_API_ROCKS_PER_HOUR_ALL", "100000"))
# Feedback is typed by hand and read by one person: no player writes more
# than a few messages an hour, and what everyone together may send in a day
# is what a flood can leave to be read - 500 messages of 16 KB at most, 8 MB.
FEEDBACK_PER_HOUR = int(os.environ.get("BEDROCK_API_FEEDBACK_PER_HOUR", "5"))          # messages, from one address
FEEDBACK_PER_DAY = int(os.environ.get("BEDROCK_API_FEEDBACK_PER_DAY", "20"))
FEEDBACK_PER_DAY_ALL = int(os.environ.get("BEDROCK_API_FEEDBACK_PER_DAY_ALL", "500"))  # ...from everyone
# A bug report may send the player's debug folder after it, as a zip (POST
# /v1/feedback/<id>/debug). One zip, in bytes: three or four snapshots of a
# 5120 x 1440 screen and the logs
FEEDBACK_DEBUG_MAX = int(os.environ.get("BEDROCK_API_FEEDBACK_DEBUG_MAX", str(32 * 1024 * 1024)))
# ...from one address in a day: a bug is reported once or twice, and each zip
# is 32 MiB to take in and to look through
FEEDBACK_DEBUG_PER_DAY = int(os.environ.get("BEDROCK_API_FEEDBACK_DEBUG_PER_DAY", "3"))
# ...all that are kept, in bytes: what the data volume has to spare, and the
# most a flood can leave there
FEEDBACK_DEBUG_TOTAL = int(os.environ.get("BEDROCK_API_FEEDBACK_DEBUG_TOTAL", str(2 * 1024 ** 3)))
# ...how many days one is kept: it holds a player's logs and screen, and a bug
# is looked into within weeks
FEEDBACK_DEBUG_DAYS = int(os.environ.get("BEDROCK_API_FEEDBACK_DEBUG_DAYS", "90"))
# ...and how long the token holds that lets it in: Bedrock sends the zip right
# after the message, and 32 MiB take minutes on a slow line
FEEDBACK_UPLOAD_MINUTES = int(os.environ.get("BEDROCK_API_FEEDBACK_UPLOAD_MINUTES", "60"))
MAX_BODY = 16 * 1024
MAX_ROCK_BODY = 64 * 1024     # a batch of rocks: up to 50, each with its composition
MAX_FEEDBACK_BODY = 16 * 1024  # a message: 4000 characters of up to four bytes each
STATION_DAYS = 7              # /stations: how old a station's last reading may be
QUOTE_DAYS_MAX = 60           # /quotes: the most days asked for at once
QUOTES_MAX = 5000
OBSERVED_PAST = 3 * 86400     # a reading sent this late is still taken (Bedrock was offline)
OBSERVED_FUTURE = 600         # ...and one this far ahead (a clock a little fast)

# The readings that make a station's state now, each sender's newest: hours
# rather than minutes while few players send - a workload moves slowly
# (Checkmate went from 103 to 124 % in four hours of 11 October 2026, and
# stayed moderate)
CONSENSUS_SECONDS = 3 * 3600
OUTLIER_POINTS = 15           # two capacities this far apart - or 25 % of the larger - tell different things
STATION_READINGS_PER_HOUR = 12  # from one sender, for one station
SOURCE_HOURS = 48             # how long a reading keeps the token that tells senders apart
RANGE_DAYS = 30               # a workload level's capacity span is learned over this long
RANGE_MIN_READINGS = 10       # ...from this many readings
RANGE_MIN_SOURCES = 3         # ...by this many senders
RANGE_MARGIN = 10             # percentage points beyond a level's capacities that are still taken
YIELD_BAND = (0.85, 1.15)     # a quote's yield against the model, where its factors are known
COST_BAND = (0.1, 20.0)       # cost and time far looser: what moves them is still to be learned - over
TIME_BAND = (0.1, 20.0)       # the quotes of October 2026 the model's cost came out 0.26 to 9.6 times what
                              # the terminal asked, while every yield matched it within 3 %
COUNTER_DAYS = 180
HOURLY_DAYS = 14              # requests are kept by the hour this long, by the day for COUNTER_DAYS

# What a request asked for, as the counters name it (req:<name>)
ROUTE_NAMES = {
    ("GET", "/v1/refinery/stations"): "stations",
    ("GET", "/v1/refinery/quotes"): "quotes",
    ("GET", "/v1/refinery/export.csv"): "export",
    ("GET", "/v1/health"): "health",
    ("POST", "/v1/refinery/observations"): "observations",
    ("POST", "/v1/rocks/observations"): "rocks",
    ("GET", "/v1/rocks/export.csv"): "rocks-export",
    ("POST", "/v1/feedback"): "feedback",
    ("GET", "/v1/feedback/export.csv"): "feedback-export",
    ("POST", "/v1/feedback/<id>/debug"): "feedback-debug",
    ("GET", "/v1/feedback/<id>/debug.zip"): "feedback-debug-zip",
    ("GET", "/v1/crews"): "crews",
    ("POST", "/v1/crews"): "crew-post",
    ("POST", "/v1/crews/<id>/alive"): "crew-alive",
    ("POST", "/v1/crews/<id>/extend"): "crew-extend",
    ("POST", "/v1/crews/<id>/remove"): "crew-remove",
    ("POST", "/v1/crews/<id>/report"): "crew-report",
    ("POST", "/v1/crews/<id>/drop"): "crew-drop",
    ("POST", "/v1/link"): "link",
    ("GET", "/v1/link/<handle>"): "link-state",
    ("POST", "/v1/link/codes"): "link-codes",
    ("POST", "/v1/link/unlink"): "link-unlink",
    ("POST", "/v1/link/rep"): "link-rep",
    ("GET", "/v1/link/discords"): "link-discords",
    ("GET", "/v1/voice/jobs"): "voice-jobs",
    ("POST", "/v1/voice/<crew>/made"): "voice-made",
    ("POST", "/v1/voice/<crew>/gone"): "voice-gone",
}
# Bedrock's own User-Agent: "Bedrock/2.6.6 (Windows)", "(Linux)" - the
# version and the platform, which is all it says
AGENT = re.compile(r"^Bedrock/(\d{1,3}(?:\.\d{1,4}){1,3}) \((Windows|Linux)\)")
# ...and since 2.6.7 the install's own number, 32 hex characters it makes
# itself the first time (stats=0 leaves it out). Installs are counted by it;
# readings are still told apart by the address, as a number is easily made up.
INSTALL = re.compile(r"^[0-9a-f]{32}$")
# Readings that do not fit - turned down, or kept as implausible - from one
# install or one address in an hour before it is held back, and for how long
MISFITS_PER_HOUR = int(os.environ.get("BEDROCK_API_MISFITS_PER_HOUR", "5"))
MISFIT_HOLD_SECONDS = int(os.environ.get("BEDROCK_API_MISFIT_HOLD_SECONDS", "600"))

# The game's own four (refinery_ui_Capacity_Low/Medium/High/Extreme), in
# order: light - no surcharge, moderate - small, heavy - moderate, extreme - large
WORKLOADS = ("light", "moderate", "heavy", "extreme")
# ...and the capacity each begins at, in per cent. The game files do not
# say; the terminals do: of the 309 plausible readings with both, from 11
# October to 1 November 2026, all but 2 fit, and so did the 28 the spans
# learned before turned away (judge).
LEVEL_FROM = (0, 100, 200, 300)
CHANNELS = ("LIVE", "PTU", "EPTU", "TECH-PREVIEW", "HOTFIX")
NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9 .'()\-]{0,63}$")
METHOD = re.compile(r"^[A-Z][A-Z_]{2,39}$")
VERSION = re.compile(r"^\d{1,3}(\.\d{1,4}){1,3}$")

# The rocks a player scanned (POST /v1/rocks/observations): what the mining
# scan panel printed for each, and its composition
ROCKS_MAX = 50                # rocks in one batch
ROCK_PARTS_MAX = 8            # lines of a rock's composition
ROCK_KG_PER_SCU = 142.857     # at density 1: one SCU of rock is 142.857 m3
ROCK_SCU_MAX = 59.3           # the largest rock model holds 59.22 SCU
# The densest element a rock of each ore can hold, from the game's element
# densities (game data 4.10.2, recheck with each patch): no rock of that ore
# weighs more per SCU
ROCK_DENSITY_MAX = {
    "Agricium": 7.14, "Aluminium": 4.03, "Aslarite": 7.14, "Beryl": 2.74, "Bexalite": 21.07, "Borase": 21.07,
    "Copper": 9.03, "Corundum": 4.03, "Gold": 21.07, "Hephaestanite": 3.2, "Ice": 1.0, "Iron": 7.87,
    "Laranite": 19.35, "Lindinium": 19.35, "Ouratite": 7.14, "Quantainium": 20.46, "Quartz": 3.2,
    "Riccite": 11.49, "Savrilium": 21.07, "Silicon": 3.2, "Stileron": 10.2, "Taranite": 10.2, "Tin": 9.03,
    "Titanium": 7.14, "Torite": 2.8, "Tungsten": 19.35,
}
ROCK_ORES = tuple(ROCK_DENSITY_MAX)
# The eight values each ore's quality comes out at - what the scan panel
# prints beside a part - from the game data (4.10.2, as Bedrock's ORE_BANDS;
# recheck with each patch). Bedrock takes a composition only where every
# quality in it is one of these, so another one was not read off a panel.
ORE_QUALITIES = {
    "Agricium": (346, 588, 667, 796, 852, 943, 971, 1000),
    "Aluminium": (318, 511, 614, 783, 896, 919, 953, 1000),
    "Aslarite": (287, 575, 602, 741, 854, 927, 963, 1000),
    "Beryl": (324, 547, 677, 717, 860, 937, 955, 1000),
    "Bexalite": (302, 597, 632, 756, 875, 941, 959, 1000),
    "Borase": (359, 584, 676, 743, 892, 903, 976, 1000),
    "Copper": (359, 593, 652, 742, 855, 917, 958, 1000),
    "Corundum": (309, 504, 665, 793, 886, 904, 971, 1000),
    "Gold": (264, 553, 644, 786, 864, 916, 959, 1000),
    "Hephaestanite": (330, 572, 692, 758, 896, 916, 975, 1000),
    "Ice": (322, 561, 659, 714, 873, 922, 966, 1000),
    "Iron": (325, 521, 664, 710, 874, 907, 970, 1000),
    "Laranite": (298, 510, 698, 707, 858, 910, 975, 1000),
    "Lindinium": (305, 585, 618, 729, 853, 930, 954, 1000),
    "Ouratite": (310, 523, 647, 779, 860, 912, 960, 1000),
    "Quantainium": (344, 514, 669, 762, 852, 901, 974, 1000),
    "Quartz": (330, 522, 641, 710, 899, 914, 969, 1000),
    "Riccite": (325, 525, 671, 743, 870, 942, 965, 1000),
    "Savrilium": (322, 580, 636, 776, 878, 905, 967, 1000),
    "Silicon": (310, 510, 672, 782, 889, 926, 968, 1000),
    "Stileron": (330, 517, 681, 747, 874, 947, 972, 1000),
    "Taranite": (310, 525, 646, 718, 853, 925, 957, 1000),
    "Tin": (340, 537, 664, 704, 880, 940, 964, 1000),
    "Titanium": (295, 516, 622, 784, 866, 916, 959, 1000),
    "Torite": (262, 528, 661, 785, 873, 944, 951, 1000),
    "Tungsten": (363, 530, 662, 787, 858, 902, 964, 1000),
}
# the ships whose rock panel Bedrock reads: the Gatac Hyun since 3.0.5
ROCK_SHIPS = ("prospector", "mole", "golem", "hyun")
# how the panel printed the resistance: white, or green or red once a laser
# on the rock had changed it
ROCK_PRINTED = ("white", "colour")
# A random number Bedrock makes at each start: one session's rocks - a rock
# and the pieces it broke into - go together, and no install or player is
# told apart by it
SESSION = re.compile(r"^[0-9a-f]{16}\Z")

# What a player wrote on Bedrock's Feedback page (POST /v1/feedback)
FEEDBACK_TEXT_MAX = 4000      # characters of a message, trimmed
FEEDBACK_NAME_MAX = 40        # ...of the name given with it
FEEDBACK_CHANNEL_MAX = 20
FEEDBACK_OS = ("windows", "linux")
FEEDBACK_SAME_HOURS = 24      # the same text from the same sender within this long is kept once
FEEDBACK_STATS_NEWEST = 100   # the admin view's messages: the newest
FEEDBACK_DEBUG_ENTRIES = 300  # files in the zip of a debug folder, at most
FEEDBACK_DEBUG_UNPACKED = 1024 ** 3   # ...and the bytes they come to unpacked, by the zip's own count
FEEDBACK_UPLOAD_STALL = 60    # seconds a zip may stand still on its way in before the service lets go of it
# A line break in a message is kept as LF however it was written: a Windows
# edit field hands back CR LF, a rich edit CR and, for Shift+Enter, VT; FF,
# NEL and Unicode's line and paragraph separators are the rest there are
LINE_BREAK = re.compile(r"\r\n?|[\x0b\x0c\x85\u2028\u2029]")
# ...and what a message may not hold: any other control character, or half a
# surrogate pair, which is no character and cannot be stored
CONTROL = re.compile(r"[\x00-\x09\x0b-\x1f\x7f-\x9f\ud800-\udfff]")
# ...a name or a channel, each on one line, no line break either
CONTROL_OR_BREAK = re.compile(r"[\x00-\x1f\x7f-\x9f\u2028\u2029\ud800-\udfff]")
# The zip of a bug report's debug folder: where it is sent - to its message,
# by the number the answer gave - and the token it comes with
# (X-Bedrock-Upload), 32 hex characters from that answer
DEBUG_ROUTE = re.compile(r"^/v1/feedback/([1-9][0-9]{0,17})/debug\Z")
# ...and the zip handed back, to the operator from inside the containers'
# network only (the admin view passes it on to whoever is logged in there)
DEBUG_FILE_ROUTE = re.compile(r"^/v1/feedback/([1-9][0-9]{0,17})/debug\.zip\Z")
UPLOAD = re.compile(r"^[0-9a-f]{32}\Z")
# ...what one that is not let in is told
DEBUG_ANSWERS = {"none": (404, "no such message"), "kept": (409, "it has its debug folder already"),
                 "token": (403, "the token does not fit, was used or holds no longer"),
                 "full": (507, "no room for it")}
# ...and the names of the files in it, by their parts: a Windows zip may
# write them with backslashes, and may name a drive
ZIP_PARTS = re.compile(r"[/\\]")
DRIVE = re.compile(r"^[A-Za-z]:")

# The crew finder (/v1/crews): a player looking for crew puts a note up from
# Bedrock's Community page - the in-game handle, the Discord name, a line of
# text, the ship, the place, the time zone - and every Bedrock lists the live
# ones. A crew lives as long as its Bedrock runs: that sends a sign of life
# every 5 minutes, and a crew without one for CREW_ALIVE_GRACE ends - however
# long ago it was posted (his word 05.12.2026; until then a crew lived 3
# hours, extended up to 12 after it was posted)
CREW_ALIVE_GRACE = 15 * 60
CREW_LIST_MOST = 100          # GET /v1/crews: the newest so many
MAX_CREW_BODY = 4 * 1024      # a crew: 140 characters of text and a few short lines, of up to four bytes each
# A post is typed by a person, a few an hour at most; a report too, and
# CREW_REPORTS_HIDE from different senders hide a crew
CREW_POSTS_PER_HOUR = int(os.environ.get("BEDROCK_API_CREW_POSTS_PER_HOUR", "6"))       # from one address
CREW_POSTS_PER_DAY = int(os.environ.get("BEDROCK_API_CREW_POSTS_PER_DAY", "20"))
CREW_POSTS_PER_DAY_ALL = int(os.environ.get("BEDROCK_API_CREW_POSTS_PER_DAY_ALL", "1000"))  # ...from everyone
CREW_LIVE_MOST = int(os.environ.get("BEDROCK_API_CREW_LIVE_MOST", "300"))     # live at once: no new one beyond
CREW_REPORTS_PER_DAY = int(os.environ.get("BEDROCK_API_CREW_REPORTS_PER_DAY", "20"))   # from one address
CREW_REPORTS_HIDE = 3
CREW_KEEP_MINUTES = 10        # an ended crew's row goes this long after it ended, once its post in Discord is gone
CREW_HIDDEN_HOURS = 48        # ...a hidden one is kept this long for the operator; no row stays longer
CREW_TEXT_MAX = 140           # characters, trimmed
CREW_SHIP_MAX = 40
CREW_PLACE_MAX = 60
CREW_HANDLE = re.compile(r"[A-Za-z0-9_-]{3,60}")     # as Game.log gives it: Handle[Ravaxx]
CREW_DISCORD = re.compile(r"[a-z0-9_.]{2,32}")       # a Discord user name, lowercase, without ".." in it
GAME_CHANNEL = re.compile(r"[A-Z-]{1,20}")           # LIVE, PTU ... as Bedrock's RockScans::channelKind names it
CREW_ID = re.compile(r"[0-9a-f]{16}")
CREW_TOKEN = re.compile(r"[0-9a-f]{32}")             # the crew's key (X-Bedrock-Crew), its Bedrock's alone
# POST /v1/crews/<id>/alive, extend, remove and report - and drop, the operator's
CREW_ROUTE = re.compile(r"^/v1/crews/([^/]{1,64})/(alive|extend|remove|report|drop)\Z")
# What a crew's text may not hold: a link, or a word that looks like a domain
CREW_LINK = re.compile(r"https?://|www\.|discord(app)?\.(gg|com|io|me)"
                       r"|\b[a-z0-9-]+\.(com|net|org|gg|io|me|tv|xyz|ru|de|co|uk|ly|app|link|site|shop|store)\b",
                       re.IGNORECASE)
# ...nor a word of the operator's list: one a line, case aside, whole words (crew_words); no file, no list
CREW_WORDS_FILE = os.environ.get("BEDROCK_CREW_WORDS", "/data/crew_words.txt")
# A crew is live while it has not ended - it was not removed, replaced or
# dropped - is not hidden, and its Bedrock gave a sign of life within
# CREW_ALIVE_GRACE, however long ago it was posted; the column ends decides
# nothing. SQL, for now less the grace.
CREW_LIVE = "ended IS NULL AND hidden IS NULL AND alive >= ?"
# Discord's #crew-finder (CrewMirror): each live crew posted there, and its
# post deleted once the crew is no longer live. Set up by the bot's token,
# in a file of its own (mode 600), the channel's id and the id of the role a
# new crew pings; no token or no channel, no mirror - the crews work in
# Bedrock alone
DISCORD_TOKEN_FILE = os.environ.get("BEDROCK_DISCORD_TOKEN_FILE", "/data/discord_bot_token")
CREW_DISCORD_CHANNEL = os.environ.get("BEDROCK_CREW_CHANNEL", "")
CREW_PING_ROLE = os.environ.get("BEDROCK_CREW_PING_ROLE", "")
# ...and the channel a test crew (X-Bedrock-Test: 1) goes to instead, pinging
# nobody; none set, no test crew is posted
CREW_TEST_CHANNEL = os.environ.get("BEDROCK_CREW_TEST_CHANNEL", "")
DISCORD_API = "https://discord.com/api/v10"
DISCORD_AGENT = "DiscordBot (https://the-forsaken.org/bedrock, %d)" % API_VERSION
DISCORD_TOKEN = re.compile(r"[A-Za-z0-9._-]{20,200}")    # a bot token: what a header can carry, nothing else
SNOWFLAKE = re.compile(r"[0-9]{1,20}")                    # Discord's ids: a channel's, a role's, a message's
# ...its markdown, and what pings: each of these in a player's words is
# escaped, so it shows as typed
DISCORD_MARKDOWN = re.compile(r"([\\*_~`|>#\-+\[\]()<@:])")
CREW_COLOUR = 15643206        # the post's, 0xEEB246
CREW_MIRROR_BACKOFF = 300     # seconds: after a failed request, again after 1, 2, 4 ... this, as they fail in a row
CREW_MIRROR_GIVE_UP = 86400   # a post, or its deletion, that failed this long is given up
CREW_MIRROR_WAIT_MOST = 3600  # ...and a 429's retry_after, waited an hour at most
CREW_MIRROR_IDLE = 300        # with nothing to do, the mirror looks again after this long at most
CREW_MIRROR_TIMEOUT = 15      # seconds one request to Discord may take
# Discord link and rep (CONTRACT_link.md): /link in Bedrock's Discord has the
# bot ask here for a code the member alone sees; Bedrock sends it with the
# handle it read off Game.log (POST /v1/link), and the account is bound to
# that handle. The bot pushes each account's rep in its server here; a crew
# of a linked handle shows the check and the handle's rep - the sum over
# every account ever linked to it. The bot's routes take the secret both
# containers share (X-Bedrock-Bot, the content of LINK_SECRET_FILE: 64
# lowercase hex, mode 600); without it, or without the file, they are not there
LINK_SECRET_FILE = os.environ.get("BEDROCK_LINK_SECRET_FILE", "/data/link_secret")
LINK_SECRET = re.compile(r"[0-9a-f]{64}")
LINK_CODE_LETTERS = "ABCDEFGHJKMNPQRSTUVWXYZ23456789"   # no 0 O 1 I L
LINK_CODE = re.compile(r"[%s]{6}" % LINK_CODE_LETTERS)
LINK_CODE_MINUTES = 10        # a code holds this long, once
LINK_CODES_PER_HOUR = 6       # codes for one Discord account
LINK_TRIES_PER_HOUR = 10      # POST /v1/link from one address, counted before the code is looked at
LINK_RECENT = 5               # an account's newest votes the bot sends, and a handle's newest shown
LINK_REASON = (8, 200)        # a vote's reason, characters
LINK_GIVER_MAX = 32           # ...and its giver's display name
LINK_COUNT_MOST = 10 ** 9     # a count of votes the bot sends, at most
MAX_LINK_BODY = 4 * 1024      # POST /v1/link: a code, a handle and a version
MAX_LINK_BOT_BODY = 16 * 1024  # ...and the bot's: five reasons of 200 characters, of up to four bytes each
DISCORD_ID = re.compile(r"[1-9][0-9]{0,19}")         # a Discord user id, decimal
LINK_ROUTE = re.compile(r"^/v1/link/([^/]+)\Z")      # GET /v1/link/<handle>
LINK_BOT_ROUTES = ("/v1/link/codes", "/v1/link/unlink", "/v1/link/rep")
# ...and a handle asked for, as the log line has it: /v1/link/<handle>
LINK_LOGGED = re.compile(r"(/v1/link/)(?!(?:codes|unlink|rep|discords)(?=[\s?#]|\Z))[^\s?#]+")
LINK_CHECK = "\u2713"         # a linked crew's post: <@id> ✓
LINK_MINUS = "\u2212"         # ...and its rep, +12 −1
# A linked handle's rep in SQL, for the row `l` of its live link: the sums over
# every account the handle ever had (rep_plus, rep_minus)
LINK_REP_SQL = ("(SELECT COALESCE(SUM(r.plus), 0) FROM link_rep r WHERE r.discord_id IN"
                " (SELECT h.discord_id FROM links h WHERE h.handle_key = l.handle_key)) AS rep_plus,"
                " (SELECT COALESCE(SUM(r.minus), 0) FROM link_rep r WHERE r.discord_id IN"
                " (SELECT h.discord_id FROM links h WHERE h.handle_key = l.handle_key)) AS rep_minus")
# The crew's name and its voice channel (CONTRACT_voice.md). The name is the
# post's title and the channel's: 3 to 32 characters on one line, trimmed,
# checked as the text is; a crew sent without one (older test builds) has ""
CREW_NAME = (3, 32)
# The bot makes a voice channel in Bedrock's Discord for each live crew with
# a name whose handle is linked, and deletes it once the crew is no longer
# live and nobody is in it. The service says what to make and what to end
# (GET /v1/voice/jobs), and keeps each channel the bot made - its invite is
# listed with the crew - until the bot says it is gone
VOICE_LIVE_MOST = 40          # channels of real crews at a time; a crew beyond gets none until one goes
VOICE_TEST_MOST = 10          # ...and of test crews
MAX_VOICE_BODY = 4 * 1024     # POST /v1/voice/<crew>/made and gone: a channel's id and an invite's code
VOICE_ROUTE = re.compile(r"^/v1/voice/([^/]{1,64})/(made|gone)\Z")
VOICE_INVITE = re.compile(r"[A-Za-z0-9-]{2,32}")     # an invite's code, as https://discord.gg/<code> takes it
VOICE_LINK = "https://discord.gg/"


def load_stations(path):
    names = set()
    try:
        with open(path, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if line and not line.startswith("#"):
                    names.add(line)
    except OSError:
        pass
    return names


def load_tables(path):
    """Bedrock's refining model (make_tables.py); {} where it is not there,
    and quotes are then judged by the rules that need no model"""
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


STATIONS = load_stations(os.environ.get("BEDROCK_API_STATIONS", os.path.join(HERE, "stations.txt")))
TABLES = load_tables(os.environ.get("BEDROCK_API_TABLES", os.path.join(HERE, "tables.json")))


def utc_day(t):
    return time.strftime("%Y-%m-%d", time.gmtime(t))


def utc_hour(t):
    return time.strftime("%Y-%m-%d %H", time.gmtime(t))


def utc_iso(t):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t))


# ---------------------------------------------------------------- a report

class Invalid(ValueError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def _number(value, low, high, what, optional=False):
    if value is None and optional:
        return None
    if isinstance(value, bool) or not isinstance(value, (int, float)) or value != value:
        raise Invalid(what, what + " is not a number")
    if value < low or value > high:
        raise Invalid(what, "%s is out of range (%s to %s)" % (what, low, high))
    return int(round(value))


def _text(value, pattern, what, optional=False):
    if value is None and optional:
        return None
    if not isinstance(value, str) or not pattern.match(value):
        raise Invalid(what, what + " is not in the expected form")
    return value


def validate(body, now):
    """A report as Bedrock sends it (README.md), checked and put in order;
    Invalid where anything in it is not what a terminal can show"""
    if not isinstance(body, dict):
        raise Invalid("report", "the report is not a JSON object")
    if body.get("v") != API_VERSION:
        raise Invalid("version", "unknown report version")
    channel = body.get("channel")
    if channel is not None and channel not in CHANNELS:
        raise Invalid("channel", "unknown channel")
    workload = body.get("workload")
    if workload is not None and workload not in WORKLOADS:
        raise Invalid("workload", "unknown workload")
    out = {
        "bedrock": _text(body.get("bedrock"), VERSION, "bedrock"),
        "game": _text(body.get("game"), VERSION, "game", optional=True),
        "channel": channel,
        "observed": _number(body.get("observed"), now - OBSERVED_PAST, now + OBSERVED_FUTURE, "observed"),
        "station": _text(body.get("station"), NAME, "station"),
        # before 4.10.2 raised every refinery's capacity, Levski stood at 42804 %
        "capacity": _number(body.get("capacity"), 0, 999999, "capacity", optional=True),
        "workload": workload,
        "quote": None,
    }
    quote = body.get("quote")
    if quote is not None:
        if not isinstance(quote, dict):
            raise Invalid("quote", "quote is not an object")
        items = quote.get("items")
        if not isinstance(items, list) or not 1 <= len(items) <= 30:
            raise Invalid("quote", "a quote has 1 to 30 items")
        q = {
            "method": _text(quote.get("method"), METHOD, "method"),
            "cost": _number(quote.get("cost"), 0, 10 ** 9, "cost"),
            "seconds": _number(quote.get("seconds"), 1, 30 * 86400, "seconds"),
            "items": [],
        }
        for item in items:
            if not isinstance(item, dict):
                raise Invalid("item", "an item is not an object")
            q["items"].append({
                "material": _text(item.get("material"), NAME, "material"),
                "quantity": _number(item.get("quantity"), 1, 10 ** 7, "quantity"),
                "quality": _number(item.get("quality"), 0, 1000, "quality", optional=True),
                "yield": _number(item.get("yield"), 0, 10 ** 7, "yield", optional=True),
            })
        out["quote"] = q
    if out["capacity"] is None and out["workload"] is None and out["quote"] is None:
        raise Invalid("empty", "nothing read: no capacity, workload or quote")
    return out


def level_of(capacity):
    """The workload level a capacity puts a refinery at (LEVEL_FROM)"""
    level = WORKLOADS[0]
    for name, start in zip(WORKLOADS, LEVEL_FROM):
        if capacity >= start:
            level = name
    return level


def judge(r, ranges, tables=None):
    """'' where a reading fits what the game does, else what does not.

    A workload level is taken only at its capacities (LEVEL_FROM), and
    extreme only up to twice what other senders saw it at (ranges,
    Store.ranges). A quote cannot yield more than was put in; where
    Bedrock's model has the factors, its yield has to come out as the
    model says - it did on every work order measured - and its cost and
    time within the bands the workload can move them."""
    tables = TABLES if tables is None else tables
    cap, level = r["capacity"], r["workload"]
    if cap is not None and level is not None:
        # Spans learned from the readings put extreme's floor at 421 % in
        # October 2026: Levski's 700 to 1000 % outnumbered every other
        # station's, and what was turned away never counted - 28 readings of
        # 303 to 404 % extreme, 172 to 175 % moderate and 206 % heavy.
        # The lowest level has no floor - Stanton Gateway (Pyro) stood at 7 % -
        # and the highest no ceiling near what was seen: Levski at 1000 % is
        # busy, not wrong. Only a capacity many times the busiest seen, 10796 %
        # at HUR-L2, is more likely a misreading than a refinery.
        i = WORKLOADS.index(level)
        floor = LEVEL_FROM[i] - RANGE_MARGIN if i > 0 else None
        ceiling = LEVEL_FROM[i + 1] + RANGE_MARGIN if i + 1 < len(WORKLOADS) else None
        if floor is not None and cap < floor or ceiling is not None and cap >= ceiling:
            if ceiling is None:
                return "capacity %d %% where %s is from %d %%" % (cap, level, LEVEL_FROM[i])
            if floor is None:
                return "capacity %d %% where %s is under %d %%" % (cap, level, LEVEL_FROM[i + 1])
            return "capacity %d %% where %s is %d-%d %%" % (cap, level, LEVEL_FROM[i], LEVEL_FROM[i + 1] - 1)
        if ceiling is None and level in ranges and cap > 2 * ranges[level][1] + RANGE_MARGIN:
            return "capacity %d %% where %s was seen up to %d %%" % (cap, level, ranges[level][1])
    q = r["quote"]
    if not q:
        return ""
    for item in q["items"]:
        if item["yield"] is not None and item["yield"] > item["quantity"] * 1.5:
            return "%s yields more than was put in" % item["material"]
    station = tables.get("stations", {}).get(r["station"])
    method = tables.get("methods", {}).get(q["method"])
    if not station or not method:
        return ""
    full = station["full"]
    cost = seconds = 0.0
    for item in q["items"]:
        ore = tables.get("ores", {}).get(item["material"])
        cell = station["materials"].get(item["material"])
        if not ore or not cell:
            return ""    # a material the model has no factors for: nothing more to judge by
        if item["yield"] is not None and ore["known"]:
            want = item["quantity"] * ore["yield"] * cell["yield"] * method["yield"]
            if want > 0 and not YIELD_BAND[0] <= item["yield"] / want <= YIELD_BAND[1]:
                return "%s yields %d where the model has %.0f" % (item["material"], item["yield"], want)
        full = full and ore["known"]
        cost += item["quantity"] * ore["cost"] * cell["cost"] * method["cost"]
        seconds += item["quantity"] * ore["time"] * cell["time"] * method["time"]
    if full and cost > 0 and not COST_BAND[0] <= q["cost"] / cost <= COST_BAND[1]:
        return "cost %d where the model has %.0f" % (q["cost"], cost)
    if full and seconds > 0 and not TIME_BAND[0] <= q["seconds"] / seconds <= TIME_BAND[1]:
        return "time %d s where the model has %.0f s" % (q["seconds"], seconds)
    return ""


def agree(a, b):
    """Two readings of a station tell the same: the same workload where both
    have one, capacities within the outlier margin where both have one"""
    if a["workload"] and b["workload"] and a["workload"] != b["workload"]:
        return False
    if a["capacity"] is not None and b["capacity"] is not None:
        if abs(a["capacity"] - b["capacity"]) > max(OUTLIER_POINTS, 0.25 * max(a["capacity"], b["capacity"])):
            return False
    return True


def consensus(readings):
    """One station's state from each sender's newest reading in
    CONSENSUS_SECONDS: the newest of them - the station as it was seen last -
    unless two or more of the others agree on something else and outnumber
    the ones that back it, when the newest of theirs stands. Confirmed once
    another sender backs it."""
    ordered = sorted(readings, key=lambda r: (r["observed"], r["id"]), reverse=True)
    shown, backing = ordered[0], 0
    for candidate in ordered:
        backers = sum(1 for r in ordered if r is not candidate and agree(r, candidate))
        against = len(ordered) - 1 - backers
        if against < 2 or against <= backers + 1:
            shown, backing = candidate, backers
            break
    return {"capacity": shown["capacity"], "workload": shown["workload"], "observed": shown["observed"],
            "sources": len(readings), "confirmed": backing >= 1}


# ---------------------------------------------------------------- a message

def _line(value, most, what):
    """A short text on one line, trimmed, of `most` characters at most, a tab
    in it as a space; None where it is left out or empty"""
    if value is None:
        return None
    if not isinstance(value, str):
        raise Invalid(what, what + " is not a text")
    value = value.strip().replace("\t", " ")
    if len(value) > most or CONTROL_OR_BREAK.search(value):
        raise Invalid(what, "%s is up to %d characters on one line" % (what, most))
    return value or None


def validate_feedback(body):
    """A message as Bedrock's Feedback page sends it (README.md), checked and
    trimmed; Invalid where it does not fit the format. Its line breaks are
    kept (LINE_BREAK), a tab becomes a space. Keys it does not have a use for
    are left aside: a newer Bedrock may send more."""
    if not isinstance(body, dict):
        raise Invalid("message", "the message is not a JSON object")
    text = body.get("text")
    if not isinstance(text, str):
        raise Invalid("text", "the message has no text")
    text = LINE_BREAK.sub("\n", text.strip()).replace("\t", " ")
    if not 1 <= len(text) <= FEEDBACK_TEXT_MAX:
        raise Invalid("text", "a message has 1 to %d characters" % FEEDBACK_TEXT_MAX)
    if CONTROL.search(text):
        raise Invalid("text", "text has a control character")
    # Bedrock's version as the other routes take it; fullmatch, as "$" alone
    # lets a line break at the end through
    version = body.get("version")
    if not isinstance(version, str) or not VERSION.fullmatch(version):
        raise Invalid("version", "version is not in the expected form")
    # the game's version as a whole number, 41003 for 4.10.3; 0 where not known
    game = _number(body.get("game"), 0, 999999, "game", optional=True)
    if game is not None and game != body["game"]:
        raise Invalid("game", "game is not a whole number")
    # the bytes of the zip a bug report wants to send after it, its debug
    # folder; 0 where none. Whether one of that size may come is not the
    # format's to say (Store.debug_ticket)
    debug = _number(body.get("debug"), 0, 2 ** 53, "debug", optional=True)
    if debug is not None and debug != body["debug"]:
        raise Invalid("debug", "debug is not a whole number")
    return {
        "text": text,
        "name": _line(body.get("name"), FEEDBACK_NAME_MAX, "name"),
        "version": version,
        "game": game or None,
        "channel": _line(body.get("channel"), FEEDBACK_CHANNEL_MAX, "channel"),
        "os": _choice(body.get("os"), FEEDBACK_OS, "os"),
        "debug": debug or None,
    }


def check_zip(path):
    """The zip in the file `path`, looked at as a bug report's debug folder;
    Invalid where it is none. Nothing in it is unpacked - a zip made to swell
    costs nothing here, and zipfile's testzip, which unpacks, is not for
    this. Only its directory is read: it starts as a zip does, has
    FEEDBACK_DEBUG_ENTRIES files at most, none with a name that leads out of
    the folder it is unpacked into (absolute, a drive letter, a ".." on the
    way), and by its own count they come to FEEDBACK_DEBUG_UNPACKED bytes at
    most."""
    with open(path, "rb") as f:
        if f.read(4) != b"PK\x03\x04":
            raise Invalid("zip", "not a zip")
        # Each file has an entry in the zip's directory, and each entry begins
        # with the same four bytes: where there are far more of those than
        # files allowed, zipfile is not asked to read them all into memory.
        entries, before = 0, b""
        f.seek(0)
        for piece in iter(lambda: f.read(1024 * 1024), b""):
            entries += (before + piece).count(b"PK\x01\x02")
            before = piece[-3:]
        if entries > 10 * FEEDBACK_DEBUG_ENTRIES:
            raise Invalid("entries", "the zip has more than %d files" % FEEDBACK_DEBUG_ENTRIES)
        f.seek(0)
        try:
            with zipfile.ZipFile(f) as z:
                files = z.infolist()
        except Exception:      # whatever zipfile makes of a directory that is none
            raise Invalid("zip", "not a zip") from None
    if not files:
        raise Invalid("zip", "not a zip")
    if len(files) > FEEDBACK_DEBUG_ENTRIES:
        raise Invalid("entries", "the zip has more than %d files" % FEEDBACK_DEBUG_ENTRIES)
    unpacked = 0
    for entry in files:
        parts = ZIP_PARTS.split(entry.orig_filename)
        if parts[0] == "" or DRIVE.match(entry.orig_filename) or ".." in parts:
            raise Invalid("name", "a file in the zip has a name that leads out of its folder")
        unpacked += entry.file_size
    if unpacked > FEEDBACK_DEBUG_UNPACKED:
        raise Invalid("size", "the zip unpacks to more than %d bytes" % FEEDBACK_DEBUG_UNPACKED)


# ---------------------------------------------------------------- a crew

_crew_words = {}              # file -> (its time and size, the pattern made of it): read again once it changes


def crew_words(path=None):
    """The operator's blocked words (CREW_WORDS_FILE: one a line, a line
    that begins with # aside) as one pattern that finds any of them as a
    whole word, case aside - a word of several parts with any white space
    between them; None where there is no file or no word in it. Read again
    once the file changes: a word added holds without a restart."""
    path = CREW_WORDS_FILE if path is None else path
    try:
        info = os.stat(path)
    except OSError:
        return None
    stamp = (info.st_mtime_ns, info.st_size)
    kept = _crew_words.get(path)
    if kept and kept[0] == stamp:
        return kept[1]
    try:
        with open(path, encoding="utf-8-sig") as f:
            words = {line.strip() for line in f}
    except (OSError, UnicodeError) as e:
        sys.stderr.write("crew words: %s\n" % e)
        return None
    words = sorted((w for w in words if w and not w.startswith("#")), key=len, reverse=True)
    pattern = None
    if words:
        pattern = re.compile(r"(?<!\w)(?:%s)(?!\w)" % "|".join(r"\s+".join(map(re.escape, w.split())) for w in words),
                             re.IGNORECASE)
    _crew_words[path] = (stamp, pattern)
    return pattern


def _crew_line(value, most, what):
    """A crew's ship or place: one line of `most` characters at most, trimmed;
    '' where it is left out"""
    if value is None:
        return ""
    if not isinstance(value, str):
        raise Invalid(what, what + " is not a text")
    value = value.strip()
    if len(value) > most or CONTROL_OR_BREAK.search(value):
        raise Invalid(what, "%s is up to %d characters on one line" % (what, most))
    return value


def validate_crew(body):
    """A crew as Bedrock's Community page posts it (README.md, POST
    /v1/crews), checked and trimmed; Invalid where it does not fit, with the
    code Bedrock tells the player by. The Discord name is kept lowercase, as
    Discord keeps it. Keys it has no use for are left aside: a newer Bedrock
    may send more."""
    if not isinstance(body, dict):
        raise Invalid("json", "the crew is not a JSON object")
    handle = body.get("handle")
    if not isinstance(handle, str) or not CREW_HANDLE.fullmatch(handle):
        raise Invalid("handle", "handle is 3 to 60 characters of A-Z, a-z, 0-9, _ and -")
    discord = body.get("discord")
    discord = discord.lower() if isinstance(discord, str) else ""
    if not CREW_DISCORD.fullmatch(discord) or ".." in discord:
        raise Invalid("discord", "discord is 2 to 32 characters of a-z, 0-9, _ and ., without ..")
    words = crew_words()
    name = crew_name(body.get("name"), words)
    text = body.get("text")
    if not isinstance(text, str):
        raise Invalid("text", "the crew has no text")
    # one line: Bedrock makes line breaks and tabs spaces, and any control
    # character left is no text it sent
    text = text.strip()
    if not 1 <= len(text) <= CREW_TEXT_MAX or CONTROL_OR_BREAK.search(text):
        raise Invalid("text", "text is 1 to %d characters on one line" % CREW_TEXT_MAX)
    if CREW_LINK.search(text):
        raise Invalid("link", "text holds a link")
    if words is not None and words.search(text):
        raise Invalid("words", "text holds a word that is not taken")
    ship = _crew_line(body.get("ship"), CREW_SHIP_MAX, "ship")
    place = _crew_line(body.get("place"), CREW_PLACE_MAX, "place")
    # whole minutes east of UTC, as the PC has it: UTC-12 to UTC+14
    tz = _number(body.get("tz"), -720, 840, "tz")
    if tz != body["tz"]:
        raise Invalid("tz", "tz is not a whole number")
    channel = body.get("channel")
    if channel is None:
        channel = ""
    if not isinstance(channel, str) or channel and not GAME_CHANNEL.fullmatch(channel):
        raise Invalid("channel", "channel is up to 20 characters of A-Z and -")
    # Bedrock's version as the other routes take it; fullmatch, as "$" alone
    # lets a line break at the end through
    version = body.get("version")
    if not isinstance(version, str) or not VERSION.fullmatch(version):
        raise Invalid("version", "version is not in the expected form")
    return {"handle": handle, "discord": discord, "text": text, "ship": ship, "place": place, "tz": tz,
            "channel": channel, "version": version, "name": name}


def crew_name(value, words):
    """A crew's name (CONTRACT_voice.md): 3 to 32 characters on one line once
    the white space is off both ends, checked as the text is - a control
    character or a line break is code name, a link code link, a word of the
    operator's list (`words`, crew_words) code words. None or "" is no name:
    an older Bedrock sends none."""
    if value is None or value == "":
        return ""
    if not isinstance(value, str):
        raise Invalid("name", "name is not a text")
    value = value.strip()
    if not CREW_NAME[0] <= len(value) <= CREW_NAME[1] or CONTROL_OR_BREAK.search(value):
        raise Invalid("name", "name is %d to %d characters on one line" % CREW_NAME)
    if CREW_LINK.search(value):
        raise Invalid("link", "name holds a link")
    if words is not None and words.search(value):
        raise Invalid("words", "name holds a word that is not taken")
    return value


def crew_listed(row):
    """A crew as GET /v1/crews lists it: whether its handle is linked to a
    Discord account (Store.crews joins the link in), and where it is, that
    account's name and the handle's rep; its name, and its voice channel's
    invite where the bot made one (Store.crews joins it in as voice_invite);
    a test crew says so"""
    columns = row.keys()
    invite = row["voice_invite"] if "voice_invite" in columns else None
    crew = {"id": row["id"], "handle": row["handle"], "discord": row["discord"], "text": row["text"],
            "ship": row["ship"], "place": row["place"], "tz": row["tz"], "channel": row["channel"],
            "posted": row["posted"], "ends": row["alive"] + CREW_ALIVE_GRACE, "linked": False, "name": row["name"],
            "voice": VOICE_LINK + invite if invite else ""}
    if "link_name" in columns and row["link_name"] is not None:
        crew.update(discord=row["link_name"], linked=True, rep={"plus": row["rep_plus"], "minus": row["rep_minus"]})
    if "test" in columns and row["test"]:
        crew["test"] = True
    return crew


def discord_escape(value):
    """A player's words for a post in Discord: its markdown escaped, so they
    show as typed and nothing in them pings"""
    return DISCORD_MARKDOWN.sub(r"\\\1", value)


def utc_offset(minutes):
    """A time zone as a crew's post names it: UTC, UTC+1, UTC-5 with a minus
    sign (U+2212), UTC+5:30"""
    if minutes == 0:
        return "UTC"
    hours, rest = divmod(abs(minutes), 60)
    return "UTC%s%d%s" % ("+" if minutes > 0 else "\u2212", hours, ":%02d" % rest if rest else "")


def crew_message(crew, role="", link=None):
    """A crew's post in #crew-finder (Discord API v10): one embed, its Ship
    and Where where they are known, Game for a channel other than LIVE; it
    pings the role where there is one, and nothing else. The crew's id goes
    along as an enforced nonce: a post sent again after its answer was lost
    gets back the message Discord made the first time instead of a second
    one, which nothing would ever delete. A crew of a linked handle - `link`,
    {"discord_id", "plus", "minus"} as Store.crew_link has it - names the
    account by a mention with a check, and its rep where it has any; a test
    crew's footer says so. A crew with a name has it as the title, and who
    is looking for crew above it as the author."""
    columns = crew.keys()
    fields = []
    if crew["ship"]:
        fields.append({"name": "Ship", "value": discord_escape(crew["ship"]), "inline": True})
    if crew["place"]:
        fields.append({"name": "Where", "value": discord_escape(crew["place"]), "inline": True})
    fields.append({"name": "Time zone", "value": utc_offset(crew["tz"]), "inline": True})
    if crew["channel"] not in ("", "LIVE"):
        fields.append({"name": "Game", "value": discord_escape(crew["channel"]), "inline": True})
    if link and (link["plus"] or link["minus"]):
        fields.append({"name": "Rep", "value": "+%d %s%d" % (link["plus"], LINK_MINUS, link["minus"]), "inline": True})
    # a user mention shows the account's name and opens its profile; in an embed it never pings
    fields.append({"name": "Discord", "value": "<@%s> %s" % (link["discord_id"], LINK_CHECK) if link
                   else discord_escape(crew["discord"]), "inline": False})
    test = "test" in columns and crew["test"]
    looking = "%s is looking for crew"
    name = crew["name"] if "name" in columns else ""
    embed = {"title": discord_escape(name) if name else looking % discord_escape(crew["handle"]),
             "description": discord_escape(crew["text"]), "color": CREW_COLOUR, "fields": fields,
             "footer": {"text": "From Bedrock \u00b7 test" if test else "From Bedrock"}}
    if name:
        # an author line shows no markdown, so an escape would show: the handle
        # as it is - A-Z a-z 0-9 _ - alone, nothing in it can ping or format
        embed["author"] = {"name": looking % crew["handle"]}
    once = {"nonce": crew["id"], "enforce_nonce": True}
    if role:
        return dict({"content": "<@&%s>" % role, "allowed_mentions": {"parse": [], "roles": [role]},
                     "embeds": [embed]}, **once)
    return dict({"allowed_mentions": {"parse": [], "roles": []}, "embeds": [embed]}, **once)


def crew_voice_embed(embed, channel):
    """The embed of a crew's post with its voice channel (CONTRACT_voice.md):
    the field "Voice", a mention of the channel, not inline, after "Discord";
    nothing else changes. `embed` is the post's as it was sent."""
    embed = dict(embed)
    fields = [field for field in embed.get("fields", []) if field.get("name") != "Voice"]
    after = next((i + 1 for i, field in enumerate(fields) if field.get("name") == "Discord"), len(fields))
    embed["fields"] = fields[:after] + [{"name": "Voice", "value": "<#%s>" % channel, "inline": False}] + fields[after:]
    return embed


def discord_token(path):
    """The bot's token from its file (DISCORD_TOKEN_FILE), the token alone
    in it: None where there is no file, or no token in it. What the file
    holds is never logged."""
    try:
        with open(path, encoding="utf-8-sig") as f:
            token = f.read(4096).strip()
    except (OSError, ValueError):
        return None
    if not DISCORD_TOKEN.fullmatch(token):
        sys.stderr.write("crew mirror: %s holds no bot token\n" % path)
        return None
    if os.name == "posix" and os.stat(path).st_mode & 0o077:
        sys.stderr.write("crew mirror: others may read %s, chmod 600 it\n" % path)
    return token


class NoRedirect(urllib.request.HTTPRedirectHandler):
    """Discord's API does not redirect: a redirect is a failed request, and
    the token goes to discord.com alone"""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class CrewMirror:
    """Discord's #crew-finder kept as the crews are: each live crew posted
    there, and its post deleted once the crew ended, was removed, replaced,
    hidden or dropped - one request at a time, in a thread of its own
    (start), so no answer to Bedrock waits for Discord. What there is to do
    it takes from the database (Store.crew_mirror_next), so what was left
    when the service stopped is done when it runs again.

    A 429 waits the retry_after Discord gives. Any other failure - an error
    status, no answer - waits 1, 2, 4 ... CREW_MIRROR_BACKOFF seconds as
    they come in a row, and so does that crew's next try; a post, or its
    deletion, that failed for CREW_MIRROR_GIVE_UP is given up, and logged. A
    deletion answered 404 is done: the post is gone. Once the bot made a
    crew's voice channel, the post is edited once to name it (field Voice),
    with the same waits; an edit answered 404 is done too - a post that is
    gone is left alone. The token goes to Discord alone, never into a log
    line. `opener` opens a urllib Request as urllib's opener does: the
    tests' is a fake Discord."""

    def __init__(self, store, token, channel, role="", opener=None, test_channel=""):
        self.store = store
        self._token = token
        self.channel = channel
        self.role = role
        self.test_channel = test_channel    # a test crew's (X-Bedrock-Test), pinging nobody; "": none posted
        self.open = opener or urllib.request.build_opener(NoRedirect).open
        self.failures = 0           # requests that failed in a row, any crew's
        self.resume = 0.0           # no request before this: a 429's wait, or the backoff's
        self.stopped = threading.Event()
        self.thread = None

    def log(self, words):
        """A line for the operator, on stderr: one line, never with the token"""
        words = CONTROL_OR_BREAK.sub(" ", words.replace(self._token, "***"))
        sys.stderr.write("crew mirror: %s\n" % words[:500])

    def call(self, method, path, body=None):
        """One request to Discord: its status, its JSON (None where there is
        none), its headers and, where it went wrong, what for the log; status
        0 where no answer came"""
        data = None if body is None else json.dumps(body, ensure_ascii=False).encode("utf-8")
        request = urllib.request.Request(DISCORD_API + path, data=data, method=method)
        request.add_header("Authorization", "Bot " + self._token)
        request.add_header("User-Agent", DISCORD_AGENT)
        request.add_header("Content-Type", "application/json")
        trouble = ""
        try:
            with self.open(request, timeout=CREW_MIRROR_TIMEOUT) as reply:
                status, headers, raw = reply.status, reply.headers, reply.read(64 * 1024)
        except urllib.error.HTTPError as e:
            status, headers, trouble = e.code, e.headers, "HTTP %d" % e.code
            try:
                raw = e.read(64 * 1024)
            except Exception:       # an error answer cut short: its status is what counts
                raw = b""
            finally:
                e.close()
        except Exception as e:      # no connection, a timeout, an answer that is no HTTP: no answer at all
            return 0, None, {}, "no answer (%s: %s)" % (type(e).__name__, e)
        try:
            answer = json.loads(raw.decode("utf-8")) if raw else None
        except ValueError:
            answer = None
        if trouble and isinstance(answer, dict):     # Discord says what went wrong: {"code": 50013, "message": ...}
            trouble += " (%s %s)" % (answer.get("code", ""), str(answer.get("message", ""))[:100])
        return status, answer, headers or {}, trouble

    def step(self, now=None):
        """One request at most - the next there is to do - and how many
        seconds until the next step is due, 0 for at once"""
        now = time.time() if now is None else now
        if now < self.resume:
            return self.resume - now
        what, crew = self.store.crew_mirror_next(int(now))
        if what is None:            # nothing to do now: crew is when there may be, None where nothing waits
            return CREW_MIRROR_IDLE if crew is None else max(1, min(CREW_MIRROR_IDLE, crew - now))
        # a test crew goes to the test channel, pinging nobody; where there is no channel for it, it is not posted
        test = bool(crew["test"])
        channel = self.test_channel if test else self.channel
        if what == "edit":
            return self.edit(crew, channel, now)
        if not channel:
            self.store.crew_mirror_failed(crew["id"], int(now), give_up=True)
            if what != "post":
                self.log("crew %s's post, message %s, stays: no channel for it now" % (crew["id"], crew["message"]))
            return 0
        if what == "post":
            body = crew_message(crew, "" if test else self.role, self.store.crew_link(crew["handle"]))
            status, answer, headers, trouble = self.call("POST", "/channels/%s/messages" % channel, body)
            done = 200 <= status < 300
        else:
            status, answer, headers, trouble = self.call("DELETE", "/channels/%s/messages/%s" % (channel,
                                                                                                crew["message"]))
            done = 200 <= status < 300 or status == 404
        if status == 429:
            wait = self.retry_after(answer, headers)
            if wait is not None:
                self.resume = now + wait
                return wait
            trouble = "HTTP 429 without a retry_after"
        if done:
            self.failures = 0
        if done and what == "post":
            message = str(answer.get("id", "")) if isinstance(answer, dict) else ""
            if not SNOWFLAKE.fullmatch(message):
                # posted, but with no id to delete it by: given up, rather than posted again and again
                self.store.crew_mirror_failed(crew["id"], int(now), give_up=True)
                self.log("crew %s was posted, but Discord gave no message id: its post stays" % crew["id"])
                return 0
            # the embed as posted: the edit that names the voice channel changes nothing else
            self.store.crew_mirror_done(crew["id"], message, body["embeds"][0])
            return 0
        if done:
            self.store.crew_mirror_done(crew["id"], None)
            return 0
        self.failures += 1
        wait = min(2 ** min(self.failures - 1, 16), CREW_MIRROR_BACKOFF)
        self.resume = now + wait
        task = ("the post of crew %s" % crew["id"] if what == "post"
                else "deleting crew %s's post, message %s," % (crew["id"], crew["message"]))
        if self.store.crew_mirror_failed(crew["id"], int(now)) is None:
            self.log("gave up %s after failing for a day: %s" % (task, trouble))
        else:
            self.log("%s failed: %s; again in %d s" % (task, trouble, wait))
        return wait

    def edit(self, crew, channel, now):
        """The edit of a live crew's post that names its voice channel (field
        Voice): PATCH, its embed as it was posted - a post from before the
        service kept it is made again - with the field; as step, the seconds
        to the next step"""
        if not channel:           # no channel for its post now: left alone
            self.store.voice_edit_done(crew["id"], int(now))
            return 0
        kept = crew["post_embed"]
        embed = json.loads(kept) if kept else crew_message(crew, "", self.store.crew_link(crew["handle"]))["embeds"][0]
        status, answer, headers, trouble = self.call(
            "PATCH", "/channels/%s/messages/%s" % (channel, crew["message"]),
            {"embeds": [crew_voice_embed(embed, crew["voice_channel"])]})
        if status == 429:
            wait = self.retry_after(answer, headers)
            if wait is not None:
                self.resume = now + wait
                return wait
            trouble = "HTTP 429 without a retry_after"
        # edited - or a post that is gone, left alone
        if 200 <= status < 300 or status == 404:
            self.failures = 0
            self.store.voice_edit_done(crew["id"], int(now))
            return 0
        self.failures += 1
        wait = min(2 ** min(self.failures - 1, 16), CREW_MIRROR_BACKOFF)
        self.resume = now + wait
        task = "the edit of crew %s's post, message %s, for its voice channel," % (crew["id"], crew["message"])
        if self.store.voice_edit_failed(crew["id"], int(now)) is None:
            self.log("gave up %s after failing for a day: %s" % (task, trouble))
        else:
            self.log("%s failed: %s; again in %d s" % (task, trouble, wait))
        return wait

    @staticmethod
    def retry_after(answer, headers):
        """How long a 429 asks to wait, in seconds: its JSON's retry_after,
        else its Retry-After header; CREW_MIRROR_WAIT_MOST at most, None
        where it says nothing that is a number of seconds"""
        for value in ((answer.get("retry_after") if isinstance(answer, dict) else None),
                      headers.get("Retry-After")):
            if not isinstance(value, (int, float, str)) or isinstance(value, bool):
                continue
            try:
                seconds = float(value)
            except ValueError:
                continue
            if seconds >= 0:        # not NaN, not below 0
                return min(seconds, CREW_MIRROR_WAIT_MOST)
        return None

    def run(self):
        """Steps until stopped: between them it waits as long as the step
        said, or until a crew comes, ends or is hidden (Store.crew_news)"""
        while not self.stopped.is_set():
            self.store.crew_news.clear()
            try:
                wait = self.step()
            except Exception as e:      # the database, or a fault: the next step tries again
                self.log("%s: %s" % (type(e).__name__, e))
                wait = 60
            if wait > 0:
                self.store.crew_news.wait(wait)

    def start(self):
        self.thread = threading.Thread(target=self.run, name="crew mirror", daemon=True)
        self.thread.start()
        return self

    def stop(self):
        """Ends the thread once its step is done"""
        self.stopped.set()
        self.store.crew_news.set()


def crew_mirror(store, opener=None):
    """The crews' mirror in Discord (CrewMirror), started; None where there
    is no bot token (DISCORD_TOKEN_FILE) or no channel (CREW_DISCORD_CHANNEL,
    and for the test crews CREW_TEST_CHANNEL): the crews work in Bedrock
    alone then. With the test channel alone, the test crews are posted and
    no other."""
    token = discord_token(DISCORD_TOKEN_FILE)
    channel, role, test = CREW_DISCORD_CHANNEL.strip(), CREW_PING_ROLE.strip(), CREW_TEST_CHANNEL.strip()
    if token is not None and test and not SNOWFLAKE.fullmatch(test):
        print("bedrock-api: BEDROCK_CREW_TEST_CHANNEL is no channel id, so no test crew is posted", flush=True)
        test = ""
    why = ("no bot token in %s" % DISCORD_TOKEN_FILE if token is None
           else "no channel (BEDROCK_CREW_CHANNEL)" if not channel
           else "BEDROCK_CREW_CHANNEL is no channel id" if not SNOWFLAKE.fullmatch(channel) else "")
    if why and (token is None or not test):
        print("bedrock-api: crews not mirrored to Discord, %s" % why, flush=True)
        return None
    if why:
        print("bedrock-api: crews not mirrored to Discord, %s; test crews to channel %s, pinging nobody" % (
            why, test), flush=True)
        return CrewMirror(store, token, "", "", opener, test_channel=test).start()
    if role and not SNOWFLAKE.fullmatch(role):
        print("bedrock-api: BEDROCK_CREW_PING_ROLE is no role id, so a crew pings nobody", flush=True)
        role = ""
    print("bedrock-api: crews mirrored to Discord, channel %s, %s%s" % (
        channel, "pinging role %s" % role if role else "pinging nobody",
        "; test crews to channel %s, pinging nobody" % test if test else ""), flush=True)
    return CrewMirror(store, token, channel, role, opener, test_channel=test).start()


# -- the Discord link and rep

_link_secret = {}             # file -> (its time, size and mode, the secret in it or None): read again once it changes


def link_secret(path=None):
    """The secret the bot sends on its routes (X-Bedrock-Bot): what
    LINK_SECRET_FILE holds, 64 lowercase hex with white space around it
    aside. None where there is no file, or no such secret in it: the bot's
    routes are not there then. Read again once the file changes; what it
    holds never goes into a log line."""
    path = LINK_SECRET_FILE if path is None else path
    try:
        info = os.stat(path)
    except OSError:
        return None
    stamp = (info.st_mtime_ns, info.st_size, info.st_mode)
    kept = _link_secret.get(path)
    if kept and kept[0] == stamp:
        return kept[1]
    try:
        with open(path, encoding="utf-8-sig") as f:
            secret = f.read(4096).strip()
    except (OSError, ValueError):
        secret = ""
    if not LINK_SECRET.fullmatch(secret):
        sys.stderr.write("link: %s holds no secret (64 lowercase hex)\n" % path)
        secret = None
    elif os.name == "posix" and info.st_mode & 0o077:
        sys.stderr.write("link: others may read %s, chmod 600 it\n" % path)
    _link_secret[path] = (stamp, secret)
    return secret


def _discord_id(value):
    """A Discord user id as the bot sends it: a decimal string, 1 to 20
    digits, no leading 0"""
    if not isinstance(value, str) or not DISCORD_ID.fullmatch(value):
        raise Invalid("discord_id", "discord_id is 1 to 20 digits, no leading 0")
    return value


def validate_link_account(body):
    """POST /v1/link/codes: the account a code is for - its id and its user
    name, lowercase as CONTRACT.md's discord"""
    if not isinstance(body, dict):
        raise Invalid("json", "the body is not a JSON object")
    discord_id = _discord_id(body.get("discord_id"))
    name = body.get("discord_name")
    name = name.lower() if isinstance(name, str) else ""
    if not CREW_DISCORD.fullmatch(name) or ".." in name:
        raise Invalid("discord_name", "discord_name is 2 to 32 characters of a-z, 0-9, _ and ., without ..")
    return discord_id, name


def validate_unlink(body):
    """POST /v1/link/unlink: a member's own link ({"discord_id"}) or a
    handle a moderator frees ({"handle"}); ("discord_id", id) or ("handle",
    handle)"""
    if not isinstance(body, dict) or ("discord_id" in body) == ("handle" in body):
        raise Invalid("json", "the body is {\"discord_id\": ...} or {\"handle\": ...}")
    if "discord_id" in body:
        return "discord_id", _discord_id(body["discord_id"])
    handle = body["handle"]
    if not isinstance(handle, str) or not CREW_HANDLE.fullmatch(handle):
        raise Invalid("handle", "handle is 3 to 60 characters of A-Z, a-z, 0-9, _ and -")
    return "handle", handle


def _vote_line(value, low, high):
    """A vote's reason or its giver's name: one line of low to high
    characters, trimmed; None where it is not"""
    if not isinstance(value, str):
        return None
    value = value.strip()
    return value if low <= len(value) <= high and not CONTROL_OR_BREAK.search(value) else None


def validate_link_rep(body):
    """POST /v1/link/rep: an account's counts in Bedrock's Discord and its
    newest votes (LINK_RECENT at most), checked; Invalid where they do not
    fit, with the code the contract names"""
    if not isinstance(body, dict):
        raise Invalid("json", "the body is not a JSON object")
    discord_id = _discord_id(body.get("discord_id"))
    counts = []
    for what in ("plus", "minus"):
        n = body.get(what)
        if not isinstance(n, int) or isinstance(n, bool) or not 0 <= n <= LINK_COUNT_MOST:
            raise Invalid(what, "%s is a whole number from 0" % what)
        counts.append(n)
    recent = body.get("recent")
    if not isinstance(recent, list) or len(recent) > LINK_RECENT:
        raise Invalid("recent", "recent is a list of %d votes at most" % LINK_RECENT)
    votes = []
    for vote in recent:
        if not isinstance(vote, dict):
            raise Invalid("recent", "a vote is a JSON object")
        value, at = vote.get("value"), vote.get("at")
        reason = _vote_line(vote.get("reason"), *LINK_REASON)
        giver = _vote_line(vote.get("giver"), 1, LINK_GIVER_MAX)
        if not isinstance(value, int) or isinstance(value, bool) or value not in (1, -1):
            raise Invalid("recent", "a vote's value is 1 or -1")
        if reason is None:
            raise Invalid("recent", "a vote's reason is %d to %d characters on one line" % LINK_REASON)
        if giver is None:
            raise Invalid("recent", "a vote's giver is 1 to %d characters on one line" % LINK_GIVER_MAX)
        if not isinstance(at, int) or isinstance(at, bool) or not 0 <= at < 2 ** 40:
            raise Invalid("recent", "a vote's at is Unix seconds")
        votes.append({"value": value, "reason": reason, "giver": giver, "at": at})
    return discord_id, counts[0], counts[1], votes


def validate_link(body):
    """POST /v1/link: the code from /link in Bedrock's Discord, the handle
    Bedrock read off Game.log and Bedrock's version"""
    if not isinstance(body, dict):
        raise Invalid("json", "the body is not a JSON object")
    code = body.get("code")
    if not isinstance(code, str) or not LINK_CODE.fullmatch(code):
        raise Invalid("code", "code is 6 characters of %s" % LINK_CODE_LETTERS)
    handle = body.get("handle")
    if not isinstance(handle, str) or not CREW_HANDLE.fullmatch(handle):
        raise Invalid("handle", "handle is 3 to 60 characters of A-Z, a-z, 0-9, _ and -")
    version = body.get("version")
    if not isinstance(version, str) or not VERSION.fullmatch(version):
        raise Invalid("version", "version is not in the expected form")
    return code, handle


def validate_voice(body, made):
    """POST /v1/voice/<crew>/made ({"channel", "invite"}) and gone
    ({"channel"}): the channel's Discord id, and for made its invite's
    code; (channel, invite or None)"""
    if not isinstance(body, dict):
        raise Invalid("json", "the body is not a JSON object")
    channel = body.get("channel")
    if not isinstance(channel, str) or not DISCORD_ID.fullmatch(channel):
        raise Invalid("channel", "channel is a Discord channel id, 1 to 20 digits")
    if not made:
        return channel, None
    invite = body.get("invite")
    if not isinstance(invite, str) or not VOICE_INVITE.fullmatch(invite):
        raise Invalid("invite", "invite is an invite's code, 2 to 32 of A-Z, a-z, 0-9 and -")
    return channel, invite


# ---------------------------------------------------------------- a batch of rocks

def _real(value, low, high, what):
    """As _number, but the value as it was sent: SCU, shares and instability
    have decimals"""
    _number(value, low, high, what)
    return value


def _read(value, high, what):
    """A figure the panel printed, 0 to `high` - or -1 where Bedrock could
    not read it, kept as None"""
    if value == -1 and not isinstance(value, bool):
        return None
    return _real(value, 0, high, what)


def _choice(value, choices, what):
    """One of `choices`, or None where it is left out or empty"""
    if value is None or value == "":
        return None
    if value not in choices:
        raise Invalid(what, "unknown " + what)
    return value


def _part(part):
    """A line of a rock's composition: an ore with its share in per cent and
    its quality, or the inert materials with their share"""
    if not isinstance(part, dict):
        raise Invalid("part", "a part is not an object")
    inert = part.get("inert")
    if inert is not None and not isinstance(inert, bool):
        raise Invalid("inert", "inert is not true or false")
    percent = _real(part.get("percent"), 0, 100, "percent")
    if inert:
        return {"inert": True, "percent": percent}
    if part.get("ore") not in ROCK_ORES:
        raise Invalid("ore", "unknown ore")
    return {"ore": part["ore"], "percent": percent, "quality": _number(part.get("quality"), 0, 1000, "quality")}


def _rock(rock, now):
    if not isinstance(rock, dict):
        raise Invalid("rock", "a rock is not an object")
    if rock.get("ore") not in ROCK_ORES:
        raise Invalid("ore", "unknown ore")
    parts = rock.get("parts")
    if parts is None:
        parts = []
    if not isinstance(parts, list) or len(parts) > ROCK_PARTS_MAX:
        raise Invalid("parts", "a rock has 0 to %d parts" % ROCK_PARTS_MAX)
    place = rock.get("place")
    return {
        "observed": _number(rock.get("observed"), now - OBSERVED_PAST, now + OBSERVED_FUTURE, "observed"),
        "ore": rock["ore"],
        "mass": _real(rock.get("mass"), 1, 1000000, "mass"),             # kg
        "scu": _real(rock.get("scu"), 0.01, 100, "scu"),
        "resistance": _read(rock.get("resistance"), 100, "resistance"),  # per cent, as printed
        "printed": _choice(rock.get("printed"), ROCK_PRINTED, "printed"),
        "instability": _read(rock.get("instability"), 100000, "instability"),
        # metres to the rock; 0 where not known
        "range": _number(rock.get("range"), 0, 2000, "range", optional=True) or None,
        "ship": _choice(rock.get("ship"), ROCK_SHIPS, "ship"),
        "place": None if place in (None, "") else _text(place, NAME, "place"),
        # in the panel's order; none where the list was not read whole
        "parts": [_part(part) for part in parts],
    }


def validate_rocks(body, now):
    """A batch of rocks as Bedrock sends it (README.md), checked and put in
    order; Invalid where anything in it is not what the scan panel can show,
    and the whole batch is turned down"""
    if not isinstance(body, dict):
        raise Invalid("report", "the report is not a JSON object")
    if body.get("v") != API_VERSION:
        raise Invalid("version", "unknown report version")
    channel = body.get("channel")
    if channel is not None and channel not in CHANNELS:
        raise Invalid("channel", "unknown channel")
    rocks = body.get("rocks")
    if not isinstance(rocks, list) or not 1 <= len(rocks) <= ROCKS_MAX:
        raise Invalid("rocks", "a report has 1 to %d rocks" % ROCKS_MAX)
    return {
        "bedrock": _text(body.get("bedrock"), VERSION, "bedrock"),
        "game": _text(body.get("game"), VERSION, "game", optional=True),
        "channel": channel,
        "session": _text(body.get("session"), SESSION, "session"),
        "rocks": [_rock(rock, now) for rock in rocks],
    }


def judge_rock(rock):
    """'' where a rock's figures fit together, else what does not.

    Its mass has to lie between that of its volume at density 1 and at the
    densest element its ore can hold, with room for the panel rounding the
    mass to a kilogram and the volume to 0.01 SCU. The panel's first
    picture, before the game knows what the rock is made of, shows density 1
    and neither resistance nor instability - only ice is like that once
    scanned. Where the composition was read, its shares add up to 100 % and
    each quality is one its ore has (ORE_QUALITIES).
    A rock that does not fit is kept, marked and left out of the analysis;
    it does not hold its sender back, as a panel is easily misread."""
    mass, scu = rock["mass"], rock["scu"]
    if scu > ROCK_SCU_MAX:
        return "bigger than any rock"
    if (mass + 1) / max(0.001, scu - 0.01) < ROCK_KG_PER_SCU * 0.99:
        return "lighter than its volume"
    if (mass - 1) / (scu + 0.01) > ROCK_KG_PER_SCU * ROCK_DENSITY_MAX[rock["ore"]] * 1.01:
        return "heavier than its parts"
    if (rock["ore"] != "Ice" and rock["resistance"] == 0 and rock["instability"] == 0
            and abs(mass - ROCK_KG_PER_SCU * scu) <= max(1.5, 0.006 * mass)):
        return "not scanned yet"
    if rock["parts"] and not 98 <= sum(part["percent"] for part in rock["parts"]) <= 100.5:
        return "parts do not add up"
    if any(not part.get("inert") and part["quality"] not in ORE_QUALITIES[part["ore"]] for part in rock["parts"]):
        return "a quality its ore does not have"
    return ""


def _figure(x):
    """A figure as it was sent: 25005, not 25005.0"""
    if x is None:
        return ""
    return "%d" % x if x == int(x) else repr(x)


def parts_text(parts):
    """A rock's composition as kept (JSON) on one line, "Taranite 9.37 957;
    inert 52.11" - each ore with its share and quality, the inert share"""
    if not parts:
        return ""
    return "; ".join("inert " + _figure(p["percent"]) if p.get("inert")
                     else "%s %s %d" % (p["ore"], _figure(p["percent"]), p["quality"]) for p in json.loads(parts))


# ---------------------------------------------------------------- the store

SCHEMA = """
CREATE TABLE IF NOT EXISTS observations (
    id INTEGER PRIMARY KEY,
    digest TEXT NOT NULL UNIQUE,      -- the same reading sent twice is kept once
    received INTEGER NOT NULL,        -- server time, UTC seconds
    observed INTEGER NOT NULL,        -- when the terminal showed it
    station TEXT NOT NULL,
    known INTEGER NOT NULL,           -- the station is in stations.txt
    source TEXT,                      -- tells senders apart; NULL after SOURCE_HOURS
    plausible INTEGER NOT NULL,       -- 0: kept, but it did not fit what the game does
    reason TEXT,                      -- ...what did not
    capacity INTEGER,                 -- per cent
    workload TEXT,
    game TEXT,
    channel TEXT,
    bedrock TEXT,
    method TEXT,                      -- a quote's; NULL for a reading without one
    cost INTEGER,                     -- aUEC
    seconds INTEGER
);
CREATE INDEX IF NOT EXISTS observations_station ON observations (station, observed);
CREATE INDEX IF NOT EXISTS observations_observed ON observations (observed);
CREATE INDEX IF NOT EXISTS observations_source ON observations (source, station, received);
CREATE TABLE IF NOT EXISTS quote_items (
    observation INTEGER NOT NULL REFERENCES observations (id),
    position INTEGER NOT NULL,
    material TEXT NOT NULL,
    quantity INTEGER NOT NULL,        -- cSCU put in
    quality INTEGER,
    yield INTEGER,                    -- cSCU it comes out at
    PRIMARY KEY (observation, position)
);
CREATE TABLE IF NOT EXISTS counters (
    day TEXT NOT NULL,                -- UTC
    name TEXT NOT NULL,               -- accepted, duplicate, implausible, limited, held, rejected, rejected:<field>;
                                      -- req:<route>, agent:<version>, platform:<os>, clients, senders;
                                      -- rocks:accepted, rocks:duplicate, rocks:implausible (each rock), rocks:limited,
                                      -- rocks:held, rocks:rejected, rocks:rejected:<field> (each batch), rock-senders;
                                      -- feedback:accepted, feedback:duplicate, feedback:limited, feedback:rejected,
                                      -- feedback:rejected:<field>, feedback-senders;
                                      -- debug:offered, debug:refused, debug:stored (each message that asked to send
                                      -- its debug folder), debug:accepted, debug:rejected, debug:rejected:<why>,
                                      -- debug:denied, debug:full (each zip sent);
                                      -- crews:posted, crews:removed (by its sender, or replaced by a new post),
                                      -- crews:ended (its time was up, or no sign of life), crews:reported,
                                      -- crews:hidden, crews:dropped, crews:limited, crews:rejected,
                                      -- crews:rejected:<field>
    count INTEGER NOT NULL,
    PRIMARY KEY (day, name)
);
CREATE TABLE IF NOT EXISTS hourly (
    hour TEXT NOT NULL,               -- UTC, 'YYYY-MM-DD HH'
    name TEXT NOT NULL,               -- req:<route>
    count INTEGER NOT NULL,
    PRIMARY KEY (hour, name)
);
CREATE TABLE IF NOT EXISTS feedback (
    id INTEGER PRIMARY KEY,
    received INTEGER NOT NULL,        -- server time, UTC seconds
    source TEXT,                      -- tells senders apart; NULL after SOURCE_HOURS
    install TEXT,                     -- the install's number as Bedrock sent it; NULL where it sent none
    name TEXT,                        -- as the player gave it; NULL where none
    text TEXT NOT NULL,               -- the message, its line breaks as LF
    version TEXT NOT NULL,            -- Bedrock's
    game INTEGER,                     -- the game's, 41003 for 4.10.3; NULL where not known
    channel TEXT,
    os TEXT,                          -- windows or linux
    debug_size INTEGER,               -- the debug folder that came after it, a zip beside the database (<id>.zip):
    debug_sha256 TEXT,                -- its bytes and its sha256; NULL where none came, or it has gone again
    debug_received INTEGER,           -- ...and when it came: it goes after FEEDBACK_DEBUG_DAYS
    upload_hash TEXT,                 -- sha256 of the token that lets the zip in, for one try; NULL where none is out
    upload_until INTEGER              -- ...and when that token stops holding
);
-- the prune's: only the messages of the last two days still have a token
CREATE INDEX IF NOT EXISTS feedback_token ON feedback (received) WHERE source IS NOT NULL;
-- ...and add_feedback's and the admin view's, by when they came in
CREATE INDEX IF NOT EXISTS feedback_received ON feedback (received);
-- The crew finder's crews (POST /v1/crews). No address is kept with one: the
-- sender's token finds its live crew again, and goes when the crew ends
CREATE TABLE IF NOT EXISTS crews (
    id TEXT PRIMARY KEY,              -- 16 hex characters, made here
    token_hash TEXT NOT NULL,         -- sha256 of the token its Bedrock holds (X-Bedrock-Crew), never the token
    sender TEXT,                      -- the sender's token (Store.tokens: its install's number, else its address):
                                      -- a new post from it ends this one; NULL once the crew is not live
    posted INTEGER NOT NULL,          -- server time, UTC seconds
    ends INTEGER NOT NULL,            -- alive + CREW_ALIVE_GRACE, as the answers say; nothing goes by it (until
                                      -- 05.12.2026 its hours from the post: crew_columns puts those right)
    alive INTEGER NOT NULL,           -- its last sign of life: posted, alive or extend
    handle TEXT NOT NULL,             -- the in-game handle
    discord TEXT NOT NULL,            -- the Discord user name, lowercase
    text TEXT NOT NULL,
    ship TEXT NOT NULL,               -- '' where not known
    place TEXT NOT NULL,              -- '' where not known
    tz INTEGER NOT NULL,              -- minutes east of UTC
    channel TEXT NOT NULL,            -- the game's, LIVE, PTU ...; '' where not known
    version TEXT NOT NULL,            -- Bedrock's
    ended INTEGER,                    -- when it ended; NULL while it is live or hidden
    ending TEXT,                      -- ...how: quiet (no sign of life), removed, replaced (a new post from its
                                      -- sender) or dropped (by the operator); time (its hours were up) until 05.12.2026
    hidden INTEGER,                   -- when CREW_REPORTS_HIDE reports hid it; NULL where they did not
    message TEXT,                     -- its post in #crew-finder, Discord's id; NULL where it has none
    mirror_failing INTEGER,           -- when the Discord mirror's try at the post, or at deleting it, first failed
    mirror_tries INTEGER NOT NULL DEFAULT 0,  -- ...how often in a row it failed for this post alone
    mirror_next INTEGER,              -- ...and when it tries again; NULL: as soon as it can
    mirror_gave_up INTEGER,           -- when the mirror gave up on it, after failing for a day - or at once, where
                                      -- there is no channel for it (a test crew without BEDROCK_CREW_TEST_CHANNEL)
    test INTEGER NOT NULL DEFAULT 0,  -- 1: a test crew (X-Bedrock-Test: 1), listed and posted to test requests alone
    name TEXT NOT NULL DEFAULT '',    -- its name (CONTRACT_voice.md): the post's title and its voice channel's; ''
                                      -- where it was sent without one
    post_embed TEXT                   -- the embed of its post as it went to Discord, JSON: the edit that names its
                                      -- voice channel changes nothing else; NULL where it has no post
);
-- each sender's report of a crew, once: they go with the crew
CREATE TABLE IF NOT EXISTS crew_reports (
    crew TEXT NOT NULL,               -- crews.id
    sender TEXT NOT NULL,             -- the reporter's token, as crews.sender
    received INTEGER NOT NULL,
    PRIMARY KEY (crew, sender)
);
-- Discord link (CONTRACT_link.md). A code the bot asked for, one live per
-- Discord account: of the code only its sha256 is kept, with the account
-- and when it stops holding; it goes once it is used or over
CREATE TABLE IF NOT EXISTS link_codes (
    discord_id TEXT PRIMARY KEY,      -- the account's Discord id, decimal
    discord_name TEXT NOT NULL,       -- ...its user name, as the bot sent it
    code_hash TEXT NOT NULL,          -- sha256 of the code, never the code
    until INTEGER NOT NULL            -- LINK_CODE_MINUTES after it was made
);
CREATE INDEX IF NOT EXISTS link_codes_hash ON link_codes (code_hash);
-- Every link made, kept as long as the rep is: an account bound to a handle
-- from `since` to `until`, NULL while it holds - one live link per handle and
-- per account. A handle's rep sums the rep of every account it ever had. No
-- address is kept
CREATE TABLE IF NOT EXISTS links (
    id INTEGER PRIMARY KEY,
    handle_key TEXT NOT NULL,         -- the handle, lowercase: handles are compared without case
    handle TEXT NOT NULL,             -- ...as Bedrock sent it when the link was made
    discord_id TEXT NOT NULL,
    discord_name TEXT NOT NULL,       -- the account's user name, as its newest code had it
    since INTEGER NOT NULL,           -- server time, UTC seconds
    until INTEGER                     -- unlinked, freed by a moderator, or moved to another handle; NULL: it holds
);
CREATE UNIQUE INDEX IF NOT EXISTS links_handle ON links (handle_key) WHERE until IS NULL;
CREATE UNIQUE INDEX IF NOT EXISTS links_discord ON links (discord_id) WHERE until IS NULL;
CREATE INDEX IF NOT EXISTS links_history ON links (handle_key, discord_id);
CREATE INDEX IF NOT EXISTS links_account ON links (discord_id);
-- Each account's rep in Bedrock's Discord as the bot pushed it last: kept for
-- an account linked now or before, or one that holds a live code
CREATE TABLE IF NOT EXISTS link_rep (
    discord_id TEXT PRIMARY KEY,
    plus INTEGER NOT NULL,
    minus INTEGER NOT NULL,
    recent TEXT NOT NULL,             -- its newest LINK_RECENT votes, JSON as POST /v1/link/rep sends them
    updated INTEGER NOT NULL
);
-- Crew voice channels (CONTRACT_voice.md): each channel the bot made for a
-- crew, kept until the bot says it is gone - once the crew is no longer live
-- and nobody is in it. The crew's row may go before it
CREATE TABLE IF NOT EXISTS crew_voice (
    crew TEXT PRIMARY KEY,            -- crews.id
    channel TEXT NOT NULL UNIQUE,     -- the voice channel's Discord id
    invite TEXT NOT NULL,             -- its invite's code: https://discord.gg/<code>
    owner TEXT NOT NULL,              -- the Discord account linked to the crew's handle when it was made; '' for none
    test INTEGER NOT NULL,            -- 1: a test crew's
    made INTEGER NOT NULL,            -- server time, UTC seconds
    edited INTEGER,                   -- when the crew's post was edited to name it (field Voice), or found gone, or
                                      -- the edit given up after failing for a day; NULL while it is to do
    edit_failing INTEGER,             -- ...when the edit first failed
    edit_tries INTEGER NOT NULL DEFAULT 0,  -- ...how often in a row
    edit_next INTEGER                 -- ...and when it tries again
);
CREATE TABLE IF NOT EXISTS rocks (
    id INTEGER PRIMARY KEY,
    received INTEGER NOT NULL,        -- server time, UTC seconds
    observed INTEGER NOT NULL,        -- when the scan panel showed it
    source TEXT,                      -- tells senders apart; NULL after SOURCE_HOURS
    sender_nth INTEGER,               -- which of its sender's rocks of the UTC day it was, 1 for the first
    session TEXT NOT NULL,            -- the random number of the Bedrock start that sent it
    bedrock TEXT,
    game TEXT,
    channel TEXT,
    ore TEXT NOT NULL,
    mass REAL NOT NULL,               -- kg
    scu REAL NOT NULL,
    resistance REAL,                  -- per cent, as printed; NULL where it was not read
    printed TEXT,                     -- white, or colour: a laser on the rock had changed it
    instability REAL,                 -- NULL where it was not read
    range_m INTEGER,                  -- metres to the rock; NULL where not known
    ship TEXT,
    place TEXT,
    parts TEXT,                       -- the composition as JSON, in the panel's order; NULL where not read whole
    implausible TEXT,                 -- what does not fit (judge_rock); NULL where it all does
    UNIQUE (session, observed, ore, mass, scu)   -- the same rock sent twice is kept once
);
-- the prune's: only the rocks of the last two days still have a token
CREATE INDEX IF NOT EXISTS rocks_token ON rocks (received) WHERE source IS NOT NULL;
-- ...and add_rocks', counting a sender's rocks of the day
CREATE INDEX IF NOT EXISTS rocks_source ON rocks (source) WHERE source IS NOT NULL;
"""


class Store:
    def __init__(self, path):
        self.path = path
        self.lock = threading.Lock()   # one writer at a time
        self.salts = {}                # UTC day -> salt; in memory only, so the tokens cannot be undone
        self.salt_lock = threading.Lock()
        self.seen = {}                 # (what, UTC day) -> the tokens seen that day; in memory only
        db = self._db()
        try:
            db.execute("PRAGMA journal_mode=WAL")
            db.executescript(SCHEMA)
        finally:
            db.close()
        # the debug folders that come with bug reports are kept beside the database, each a zip
        self.debug_folder = os.path.join(os.path.dirname(os.path.abspath(path)), "feedback")
        self.debug_columns()
        # a crews table from before the test crews gets their column
        self.crew_columns()
        # set where a crew came, ended or was hidden: the Discord mirror's cue to post or delete
        self.crew_news = threading.Event()

    def _db(self):
        db = sqlite3.connect(self.path, timeout=10)
        db.row_factory = sqlite3.Row
        db.execute("PRAGMA foreign_keys=ON")
        return db

    # -- telling senders apart

    def source(self, address, now):
        """The sender's token for today: the same address gives the same one
        all day, another day another one, and without the salt - which never
        leaves memory - no one can tell which address it came from"""
        day = utc_day(now)
        with self.salt_lock:
            salt = self.salts.get(day)
            if salt is None:
                salt = self.salts[day] = secrets.token_bytes(32)
        return hmac.new(salt, address.encode("utf-8", "replace"), hashlib.sha256).hexdigest()[:16]

    def tokens(self, address, now):
        """The tokens an address had over the last day: today's first and,
        while its salt is kept, yesterday's"""
        tokens = [self.source(address, now)]
        with self.salt_lock:
            before = utc_day(now - 86400) in self.salts
        if before:
            tokens.append(self.source(address, now - 86400))
        return tokens

    def readings_by(self, source, station, now):
        db = self._db()
        try:
            return db.execute("SELECT COUNT(*) FROM observations WHERE source = ? AND station = ? AND received >= ?",
                              (source, station, now - 3600)).fetchone()[0]
        finally:
            db.close()

    # -- what the game does, as the senders saw it

    def ranges(self, now):
        """Each workload level's span of capacities over RANGE_DAYS - the
        10th to the 90th percentile of the plausible readings with it, where
        RANGE_MIN_READINGS of them came from RANGE_MIN_SOURCES senders - and
        only while the levels' medians rise in the game's order; else {}.
        judge takes only extreme's top from them; where each level begins
        is LEVEL_FROM."""
        db = self._db()
        try:
            rows = db.execute(
                "SELECT workload, capacity, source FROM observations WHERE plausible = 1 AND workload IS NOT NULL"
                " AND capacity IS NOT NULL AND observed >= ?", (now - RANGE_DAYS * 86400,)).fetchall()
        finally:
            db.close()
        values = collections.defaultdict(list)
        senders = collections.defaultdict(set)
        for i, row in enumerate(rows):
            values[row["workload"]].append(row["capacity"])
            senders[row["workload"]].add(row["source"] or "#%d" % i)   # an old reading counts as a sender of its own
        out, medians = {}, []
        for level in WORKLOADS:
            caps = sorted(values.get(level, []))
            if len(caps) < RANGE_MIN_READINGS or len(senders[level]) < RANGE_MIN_SOURCES:
                continue
            pick = lambda q: caps[int(round(q * (len(caps) - 1)))]
            out[level] = (pick(0.1), pick(0.9))
            medians.append(statistics.median(caps))
        if any(b <= a for a, b in zip(medians, medians[1:])):
            return {}
        return out

    # -- keeping and counting

    def add(self, r, now, source, reason):
        """Keeps a checked report; False where the same reading is kept already"""
        digest = hashlib.sha256(json.dumps(
            [r["station"], r["observed"], r["capacity"], r["workload"], r["quote"]],
            sort_keys=True).encode("utf-8")).hexdigest()
        q = r["quote"] or {}
        with self.lock:
            db = self._db()
            try:
                with db:
                    cur = db.execute(
                        "INSERT OR IGNORE INTO observations (digest, received, observed, station, known, source,"
                        " plausible, reason, capacity, workload, game, channel, bedrock, method, cost, seconds)"
                        " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                        (digest, now, r["observed"], r["station"], int(r["station"] in STATIONS), source,
                         int(not reason), reason or None, r["capacity"], r["workload"], r["game"], r["channel"],
                         r["bedrock"], q.get("method"), q.get("cost"), q.get("seconds")))
                    if cur.rowcount == 0:
                        return False
                    for i, item in enumerate(q.get("items", [])):
                        db.execute("INSERT INTO quote_items VALUES (?, ?, ?, ?, ?, ?)",
                                   (cur.lastrowid, i, item["material"], item["quantity"], item["quality"],
                                    item["yield"]))
                return True
            finally:
                db.close()

    def add_rocks(self, batch, now, source, reasons):
        """Keeps a checked batch of rocks, each with what did not fit ('' where
        it all did) and which of its sender's rocks of the day it is; for each
        rock whether it is new - the same rock sent twice is kept once"""
        new = []
        with self.lock:
            db = self._db()
            try:
                with db:
                    # A token is one sender's for one UTC day, so its rocks are
                    # that day's: the analysis counts no sender for more than so
                    # many, and one who sends thousands weighs no more than a
                    # player who mined all day. (A restart of the service starts
                    # the day's count again: the salt dies with it.)
                    nth = db.execute("SELECT COUNT(*) FROM rocks WHERE source = ?", (source,)).fetchone()[0]
                    for rock, reason in zip(batch["rocks"], reasons):
                        parts = json.dumps(rock["parts"], separators=(",", ":")) if rock["parts"] else None
                        cur = db.execute(
                            "INSERT OR IGNORE INTO rocks (received, observed, source, sender_nth, session, bedrock,"
                            " game, channel, ore, mass, scu, resistance, printed, instability, range_m, ship, place,"
                            " parts, implausible) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                            (now, rock["observed"], source, nth + 1, batch["session"], batch["bedrock"],
                             batch["game"], batch["channel"], rock["ore"], rock["mass"], rock["scu"],
                             rock["resistance"], rock["printed"], rock["instability"], rock["range"], rock["ship"],
                             rock["place"], parts, reason or None))
                        if cur.rowcount == 1:
                            nth += 1
                        new.append(cur.rowcount == 1)
                return new
            finally:
                db.close()

    def add_feedback(self, message, now, tokens, install, allow, found=None):
        """Keeps a checked message. False where its sender - the install by
        its number, else the address by its tokens (Store.tokens) - sent the
        same text within FEEDBACK_SAME_HOURS: it is kept once. None where it
        is new and `allow` has no room for it: only a message that would be
        kept counts against the limits. `found`, a dict where given, gets the
        `id` of the message: the one kept now, or the one kept already."""
        since = now - FEEDBACK_SAME_HOURS * 3600
        with self.lock:
            db = self._db()
            try:
                with db:
                    if install:
                        same = db.execute("SELECT id FROM feedback WHERE install = ? AND text = ? AND received > ?",
                                          (install, message["text"], since))
                    else:
                        # (the tokens outlast the day the text is held against, SOURCE_HOURS - but
                        # not a restart of the service: the salts die with it)
                        same = db.execute("SELECT id FROM feedback WHERE install IS NULL AND source IN (%s)"
                                          " AND text = ? AND received > ?" % ",".join("?" * len(tokens)),
                                          list(tokens) + [message["text"], since])
                    same = same.fetchone()
                    if same:
                        if found is not None:
                            found["id"] = same["id"]
                        return False
                    if not allow():
                        return None
                    kept = db.execute(
                        "INSERT INTO feedback (received, source, install, name, text, version, game, channel,"
                        " os) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                        (now, tokens[0], install, message["name"], message["text"], message["version"],
                         message["game"], message["channel"], message["os"]))
                    if found is not None:
                        found["id"] = kept.lastrowid
                return True
            finally:
                db.close()

    # -- a bug report's debug folder, a zip beside the database

    def debug_columns(self):
        """A feedback table from before the debug folders gets their columns,
        and the indexes for them: few messages have a zip, or a token out"""
        db = self._db()
        try:
            have = {row["name"] for row in db.execute("PRAGMA table_info(feedback)")}
            with db:
                for column, kind in (("debug_size", "INTEGER"), ("debug_sha256", "TEXT"),
                                     ("debug_received", "INTEGER"), ("upload_hash", "TEXT"),
                                     ("upload_until", "INTEGER")):
                    if column not in have:
                        db.execute("ALTER TABLE feedback ADD COLUMN %s %s" % (column, kind))
                db.execute("CREATE INDEX IF NOT EXISTS feedback_debug ON feedback (debug_received)"
                           " WHERE debug_size IS NOT NULL")
                db.execute("CREATE INDEX IF NOT EXISTS feedback_upload ON feedback (upload_until)"
                           " WHERE upload_hash IS NOT NULL")
        finally:
            db.close()

    def debug_path(self, number):
        """Where message `number`'s zip is kept"""
        return os.path.join(self.debug_folder, "%d.zip" % number)

    @staticmethod
    def _debug_bytes(db):
        return db.execute("SELECT COALESCE(SUM(debug_size), 0) FROM feedback"
                          " WHERE debug_size IS NOT NULL").fetchone()[0]

    def debug_count(self):
        db = self._db()
        try:
            return db.execute("SELECT COUNT(*) FROM feedback WHERE debug_size IS NOT NULL").fetchone()[0]
        finally:
            db.close()

    def debug_ticket(self, number, size, now, allow):
        """A token that lets a zip of `size` bytes in as message `number`'s
        debug folder, and None - or None and why there is none: "stored"
        where the message has its zip, "refused" where a zip may not be that
        large, the zips kept leave no room for it, or `allow` - its sender's
        zips of the day - has none. Only the token's sha256 is kept, with the
        time it holds until; it takes the place of one given before."""
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT debug_size FROM feedback WHERE id = ?", (number,)).fetchone()
                    if row is not None and row["debug_size"] is not None:
                        return None, "stored"
                    if (row is None or size > FEEDBACK_DEBUG_MAX
                            or self._debug_bytes(db) + size > FEEDBACK_DEBUG_TOTAL or not allow()):
                        return None, "refused"
                    token = secrets.token_hex(16)
                    db.execute("UPDATE feedback SET upload_hash = ?, upload_until = ? WHERE id = ?",
                               (hashlib.sha256(token.encode("ascii")).hexdigest(),
                                now + FEEDBACK_UPLOAD_MINUTES * 60, number))
                    return token, None
            finally:
                db.close()

    def debug_claim(self, number, token, size, now):
        """Whether a zip of `size` bytes may come in as message `number`'s
        with `token`: "none" where there is no such message, "kept" where it
        has its zip, "token" where the token is not the one given for it, was
        used or holds no longer, "full" where the zips kept leave no room.
        Else None - and the token is used up: it lets one zip try."""
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT debug_size, upload_hash, upload_until FROM feedback WHERE id = ?",
                                     (number,)).fetchone()
                    if row is None:
                        return "none"
                    if row["debug_size"] is not None:
                        return "kept"
                    given = hashlib.sha256((token or "").encode("ascii", "replace")).hexdigest()
                    if (not token or not row["upload_hash"] or not hmac.compare_digest(given, row["upload_hash"])
                            or row["upload_until"] < now):
                        return "token"
                    if self._debug_bytes(db) + size > FEEDBACK_DEBUG_TOTAL:
                        return "full"
                    db.execute("UPDATE feedback SET upload_hash = NULL, upload_until = NULL WHERE id = ?", (number,))
                    return None
            finally:
                db.close()

    def debug_keep(self, number, part, size, sha256, now):
        """Keeps the checked zip in the file `part` as message `number`'s:
        moved to its place beside the database, its size and sha256 with the
        message. "none", "kept" or "full" as debug_claim, where that has come
        to be so since - the file is then left where it is; else None."""
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT debug_size FROM feedback WHERE id = ?", (number,)).fetchone()
                    if row is None:
                        return "none"
                    if row["debug_size"] is not None:
                        return "kept"
                    if self._debug_bytes(db) + size > FEEDBACK_DEBUG_TOTAL:
                        return "full"
                    os.replace(part, self.debug_path(number))
                    db.execute("UPDATE feedback SET debug_size = ?, debug_sha256 = ?, debug_received = ?"
                               " WHERE id = ?", (size, sha256, now, number))
                    return None
            finally:
                db.close()

    def debug_size(self, number):
        """The bytes of message `number`'s zip, None where it has none"""
        db = self._db()
        try:
            row = db.execute("SELECT debug_size FROM feedback WHERE id = ? AND debug_size IS NOT NULL",
                             (number,)).fetchone()
        finally:
            db.close()
        return None if row is None else row[0]

    def debug_copy(self, number, target):
        """Message `number`'s zip copied to the file `target`, for whoever
        runs the service; how many bytes, None where the message has none"""
        db = self._db()
        try:
            row = db.execute("SELECT debug_size FROM feedback WHERE id = ? AND debug_size IS NOT NULL",
                             (number,)).fetchone()
        finally:
            db.close()
        if row is None:
            return None
        size = 0
        with open(self.debug_path(number), "rb") as zipped, open(target, "wb") as out:
            for piece in iter(lambda: zipped.read(1024 * 1024), b""):
                out.write(piece)
                size += len(piece)
        return size

    # -- the crew finder's crews

    def crew_columns(self):
        """A crews table from before the test crews, or the crews' names,
        gets their columns; and a crew that has not ended gets the end its
        sign of life gives it (alive + CREW_ALIVE_GRACE) where its row is
        from before 05.12.2026 and says its hours"""
        db = self._db()
        try:
            have = {row["name"] for row in db.execute("PRAGMA table_info(crews)")}
            with db:
                for column, kind in (("test", "INTEGER NOT NULL DEFAULT 0"), ("name", "TEXT NOT NULL DEFAULT ''"),
                                     ("post_embed", "TEXT")):
                    if column not in have:
                        db.execute("ALTER TABLE crews ADD COLUMN %s %s" % (column, kind))
                db.execute("UPDATE crews SET ends = alive + ? WHERE ended IS NULL AND ends != alive + ?",
                           (CREW_ALIVE_GRACE, CREW_ALIVE_GRACE))
        finally:
            db.close()

    def end_crews(self, now):
        """Ends each live crew whose Bedrock gave no sign of life for
        CREW_ALIVE_GRACE, however long ago it was posted - wherever a request
        or the prune round finds one - counted (crews:ended; a test crew is
        not), and cues the Discord mirror to delete its post; how many"""
        due = "ended IS NULL AND hidden IS NULL AND alive < ?"
        args = (now - CREW_ALIVE_GRACE,)
        db = self._db()
        try:
            if db.execute("SELECT 1 FROM crews WHERE " + due + " LIMIT 1", args).fetchone() is None:
                return 0
        finally:
            db.close()
        with self.lock:
            db = self._db()
            try:
                with db:
                    counted = db.execute("SELECT COUNT(*) FROM crews WHERE test = 0 AND " + due, args).fetchone()[0]
                    ended = db.execute(
                        "UPDATE crews SET ended = alive + ?, sender = NULL, ending = 'quiet' WHERE " + due,
                        (CREW_ALIVE_GRACE,) + args).rowcount
            finally:
                db.close()
        if counted:
            self.tally_many(now, [("crews:ended", counted)])
        if ended:
            self.crew_news.set()
        return ended

    def crews_live(self, now):
        """How many crews are live"""
        db = self._db()
        try:
            return db.execute("SELECT COUNT(*) FROM crews WHERE " + CREW_LIVE,
                              (now - CREW_ALIVE_GRACE,)).fetchone()[0]
        finally:
            db.close()

    def crews(self, now, test=False):
        """The live crews as GET /v1/crews lists them, the newest first,
        CREW_LIST_MOST at most, each with its handle's link where it has one
        and the handle's rep, and its voice channel's invite where it has
        one; the test crews only where `test` - a request with
        X-Bedrock-Test: 1"""
        self.end_crews(now)
        db = self._db()
        try:
            rows = db.execute(
                "SELECT crews.*, l.discord_name AS link_name, " + LINK_REP_SQL + ", v.invite AS voice_invite FROM crews"
                " LEFT JOIN links l ON l.handle_key = lower(crews.handle) AND l.until IS NULL"
                " LEFT JOIN crew_voice v ON v.crew = crews.id"
                " WHERE " + CREW_LIVE + ("" if test else " AND crews.test = 0") +
                " ORDER BY posted DESC, crews.rowid DESC LIMIT ?",
                (now - CREW_ALIVE_GRACE, CREW_LIST_MOST)).fetchall()
        finally:
            db.close()
        return [crew_listed(row) for row in rows]

    def add_crew(self, crew, now, tokens, allow, test=False):
        """Keeps a checked crew from the sender with these tokens (tokens: of
        its install's number, else its address), and ends the sender's live
        crew where it has one - a test crew (`test`) as any other. None where
        CREW_LIVE_MOST others are live, or `allow` - the sender's posts - has
        no room: only a crew that is kept counts against the limits. Else its
        id, its token, when it ends and how many it replaced that were no
        test crews; of the token only its sha256 is kept."""
        self.end_crews(now)
        token = secrets.token_hex(16)
        live = (now - CREW_ALIVE_GRACE,)
        with self.lock:
            db = self._db()
            try:
                with db:
                    own = [(row["id"], row["test"]) for row in db.execute(
                        "SELECT id, test FROM crews WHERE sender IN (%s) AND %s" % (",".join("?" * len(tokens)),
                                                                                    CREW_LIVE),
                        list(tokens) + list(live))]
                    others = db.execute("SELECT COUNT(*) FROM crews WHERE " + CREW_LIVE, live).fetchone()[0] - len(own)
                    if others >= CREW_LIVE_MOST or not allow():
                        return None
                    db.executemany("UPDATE crews SET ended = ?, ending = 'replaced', sender = NULL WHERE id = ?",
                                   [(now, number) for number, _ in own])
                    number = secrets.token_hex(8)
                    while db.execute("SELECT 1 FROM crews WHERE id = ?", (number,)).fetchone():
                        number = secrets.token_hex(8)
                    db.execute(
                        "INSERT INTO crews (id, token_hash, sender, posted, ends, alive, handle, discord, text, ship,"
                        " place, tz, channel, version, test, name) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?,"
                        " ?, ?)",
                        (number, hashlib.sha256(token.encode("ascii")).hexdigest(), tokens[0], now,
                         now + CREW_ALIVE_GRACE, now, crew["handle"], crew["discord"], crew["text"], crew["ship"],
                         crew["place"], crew["tz"], crew["channel"], crew["version"], 1 if test else 0,
                         crew.get("name", "")))
            finally:
                db.close()
        self.crew_news.set()
        return {"id": number, "token": token, "ends": now + CREW_ALIVE_GRACE,
                "replaced": sum(1 for _, was_test in own if not was_test)}

    def crew_by_owner(self, number, token, now, what, found=None):
        """POST /v1/crews/<id>/alive, extend or remove from the crew's own
        Bedrock, with its token: ("gone", None) where the crew is not live,
        ("token", None) where the token is not its. Else alive - and extend,
        which only older test builds send - is a sign of life: (None, when
        the crew ends unless another comes, its sign of life + CREW_ALIVE_GRACE);
        remove ends the crew now: (None, now). `found`, where given, learns
        whether the crew is a test crew."""
        self.end_crews(now)
        why, ends = None, None
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT token_hash, alive, test FROM crews WHERE id = ? AND " + CREW_LIVE,
                                     (number, now - CREW_ALIVE_GRACE)).fetchone()
                    given = hashlib.sha256((token or "").encode("ascii", "replace")).hexdigest()
                    if row is not None and found is not None:
                        found["test"] = bool(row["test"])
                    if row is None:
                        why = "gone"
                    elif not token or not hmac.compare_digest(given, row["token_hash"]):
                        why = "token"
                    elif what == "remove":
                        db.execute("UPDATE crews SET ended = ?, ending = 'removed', sender = NULL WHERE id = ?",
                                   (now, number))
                        ends = now
                    else:
                        alive = max(row["alive"], now)
                        ends = alive + CREW_ALIVE_GRACE
                        db.execute("UPDATE crews SET alive = ?, ends = ? WHERE id = ?", (alive, ends, number))
            finally:
                db.close()
        if what == "remove" and why is None:
            self.crew_news.set()
        return why, ends

    def report_crew(self, number, now, tokens, allow, found=None):
        """A report of a live crew from the sender with these tokens (tokens):
        "gone" where the crew is not live, "own" where it is the sender's,
        "again" where the sender reported it before - each sender counts once
        - and "limited" where `allow`, the sender's reports of the day, has no
        room; else "counted", or "hidden" where it was the CREW_REPORTS_HIDE-th
        and hid the crew. `found`, where given, learns whether the crew is a
        test crew."""
        self.end_crews(now)
        marks = ",".join("?" * len(tokens))
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT sender, test FROM crews WHERE id = ? AND " + CREW_LIVE,
                                     (number, now - CREW_ALIVE_GRACE)).fetchone()
                    if row is not None and found is not None:
                        found["test"] = bool(row["test"])
                    if row is None:
                        what = "gone"
                    elif row["sender"] in tokens:
                        what = "own"
                    elif db.execute("SELECT 1 FROM crew_reports WHERE crew = ? AND sender IN (%s)" % marks,
                                    [number] + list(tokens)).fetchone():
                        what = "again"
                    elif not allow():
                        what = "limited"
                    else:
                        db.execute("INSERT INTO crew_reports (crew, sender, received) VALUES (?, ?, ?)",
                                   (number, tokens[0], now))
                        what = "counted"
                        if db.execute("SELECT COUNT(*) FROM crew_reports WHERE crew = ?",
                                      (number,)).fetchone()[0] >= CREW_REPORTS_HIDE:
                            db.execute("UPDATE crews SET hidden = ?, sender = NULL WHERE id = ?", (now, number))
                            what = "hidden"
            finally:
                db.close()
        if what == "hidden":
            self.crew_news.set()
        return what

    def drop_crew(self, number, now):
        """The operator ends a crew, live or hidden (POST /v1/crews/<id>/drop);
        whether there was one to end"""
        self.end_crews(now)
        with self.lock:
            db = self._db()
            try:
                with db:
                    dropped = db.execute("UPDATE crews SET ended = ?, ending = 'dropped', sender = NULL"
                                         " WHERE id = ? AND ended IS NULL", (now, number)).rowcount
            finally:
                db.close()
        if dropped:
            self.crew_news.set()
        return dropped == 1

    def crew_stats(self, now, days):
        """The crews for the admin view, which go out with the stats (GET
        /v1/stats): what came of them by day over the last `days` days - the
        days with any, from the counters - how many are live, and the hidden
        ones, the newest first, each as GET /v1/crews lists a crew and with
        its reports: for the operator to drop, or to leave to go after
        CREW_HIDDEN_HOURS. Never a sender's token."""
        self.end_crews(now)
        by_day = []
        for day, names in sorted(self.counters(utc_day(now - days * 86400)).items()):
            counts = {what: names.get("crews:" + what, 0) for what in ("posted", "reported", "hidden", "removed",
                                                                        "ended")}
            if any(counts.values()):
                by_day.append(dict(day=day, **counts))
        db = self._db()
        try:
            live = db.execute("SELECT COUNT(*) FROM crews WHERE " + CREW_LIVE,
                              (now - CREW_ALIVE_GRACE,)).fetchone()[0]
            hidden = [dict(crew_listed(row), reports=row["reports"]) for row in db.execute(
                "SELECT *, (SELECT COUNT(*) FROM crew_reports WHERE crew = crews.id) AS reports FROM crews"
                " WHERE hidden IS NOT NULL AND ended IS NULL ORDER BY hidden DESC, rowid DESC")]
        finally:
            db.close()
        return {"days": by_day, "live": live, "hidden": hidden}

    def prune_crews(self, now):
        """Crews whose time is up end (end_crews), and rows go: a crew's
        CREW_KEEP_MINUTES after it ended, once its post in #crew-finder is
        gone - deleted, never made, or given up - and a hidden one's
        CREW_HIDDEN_HOURS after it was hidden; its reports with it. None
        stays longer than CREW_HIDDEN_HOURS after its crew stopped being live:
        without a mirror running, nobody deletes a post left behind. How many
        went."""
        self.end_crews(now)
        gone = ("(ended <= ? AND (message IS NULL OR mirror_gave_up IS NOT NULL OR ended <= ?))"
                " OR (ended IS NULL AND hidden <= ?)")
        args = (now - CREW_KEEP_MINUTES * 60, now - CREW_HIDDEN_HOURS * 3600, now - CREW_HIDDEN_HOURS * 3600)
        with self.lock:
            db = self._db()
            try:
                with db:
                    db.execute("DELETE FROM crew_reports WHERE crew IN (SELECT id FROM crews WHERE %s)" % gone, args)
                    return db.execute("DELETE FROM crews WHERE " + gone, args).rowcount
            finally:
                db.close()

    def crew_mirror_next(self, now):
        """What the Discord mirror (CrewMirror) has to do next: ("delete",
        crew) where a crew that is no longer live has its post still, else
        ("post", crew) where a live crew has none yet - the oldest first, and
        none that waits for its next try or was given up - else ("edit",
        crew with its voice_channel) where a live crew's post is to name the
        voice channel the bot made for it. (None, when) where
        there is nothing to do now: when there may be - a try comes due, or a
        posted crew's time runs out - None where nothing waits."""
        self.end_crews(now)
        due = " AND mirror_gave_up IS NULL AND (mirror_next IS NULL OR mirror_next <= ?) ORDER BY rowid LIMIT 1"
        db = self._db()
        try:
            row = db.execute("SELECT * FROM crews WHERE message IS NOT NULL AND (ended IS NOT NULL OR hidden IS NOT"
                             " NULL)" + due, (now,)).fetchone()
            if row is not None:
                return "delete", row
            row = db.execute("SELECT * FROM crews WHERE message IS NULL AND " + CREW_LIVE + due,
                             (now - CREW_ALIVE_GRACE, now)).fetchone()
            if row is not None:
                return "post", row
            # the edit that names a live crew's voice channel in its post, once both are there
            row = db.execute("SELECT crews.*, v.channel AS voice_channel FROM crews JOIN crew_voice v ON v.crew = crews.id"
                             " WHERE v.edited IS NULL AND crews.message IS NOT NULL AND " + CREW_LIVE +
                             " AND (v.edit_next IS NULL OR v.edit_next <= ?) ORDER BY v.made, v.rowid LIMIT 1",
                             (now - CREW_ALIVE_GRACE, now)).fetchone()
            if row is not None:
                return "edit", row
            # a crew is live to alive + CREW_ALIVE_GRACE, and ends a second after
            later = [db.execute("SELECT MIN(mirror_next) FROM crews WHERE mirror_gave_up IS NULL AND mirror_next > ?",
                                (now,)).fetchone()[0],
                     db.execute("SELECT MIN(alive + ? + 1) FROM crews WHERE message IS NOT NULL AND "
                                + CREW_LIVE, (CREW_ALIVE_GRACE, now - CREW_ALIVE_GRACE)).fetchone()[0],
                     db.execute("SELECT MIN(edit_next) FROM crew_voice WHERE edited IS NULL AND edit_next > ?",
                                (now,)).fetchone()[0]]
        finally:
            db.close()
        later = [t for t in later if t is not None]
        return None, min(later) if later else None

    def crew_mirror_done(self, number, message, embed=None):
        """The Discord mirror posted crew `number` - Discord's id of the post,
        `message`, and its embed as sent - or deleted its post (None): the
        tries start over"""
        with self.lock:
            db = self._db()
            try:
                with db:
                    db.execute("UPDATE crews SET message = ?, post_embed = ?, mirror_failing = NULL, mirror_tries = 0,"
                               " mirror_next = NULL WHERE id = ?",
                               (message, None if embed is None else json.dumps(embed, ensure_ascii=False), number))
            finally:
                db.close()

    def crew_mirror_failed(self, number, now, give_up=False):
        """The Discord mirror's try at crew `number`'s post, or at deleting
        it, failed: the next comes 1, 2, 4 ... CREW_MIRROR_BACKOFF seconds
        on, as they fail in a row, and none once it failed for
        CREW_MIRROR_GIVE_UP, or with give_up - given up. Seconds to the next
        try, None where it was given up."""
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT mirror_failing, mirror_tries FROM crews WHERE id = ?",
                                     (number,)).fetchone()
                    if row is None:
                        return None
                    since = now if row["mirror_failing"] is None else row["mirror_failing"]
                    tries = row["mirror_tries"] + 1
                    wait = min(2 ** min(tries - 1, 16), CREW_MIRROR_BACKOFF)
                    give_up = give_up or now - since >= CREW_MIRROR_GIVE_UP
                    db.execute("UPDATE crews SET mirror_failing = ?, mirror_tries = ?, mirror_next = ?,"
                               " mirror_gave_up = ? WHERE id = ?",
                               (since, tries, now + wait, now if give_up else None, number))
            finally:
                db.close()
        return None if give_up else wait

    # -- the Discord link and rep

    def crew_link(self, handle):
        """A handle's live link as a crew's post shows it: the account's id
        and the handle's rep, {"discord_id", "plus", "minus"}; None where the
        handle is not linked"""
        db = self._db()
        try:
            row = db.execute("SELECT l.discord_id, " + LINK_REP_SQL + " FROM links l WHERE l.handle_key = ?"
                             " AND l.until IS NULL", (handle.lower(),)).fetchone()
        finally:
            db.close()
        return None if row is None else {"discord_id": row["discord_id"], "plus": row["rep_plus"],
                                         "minus": row["rep_minus"]}

    def link_code(self, discord_id, discord_name, now, allow):
        """A new code for a Discord account (POST /v1/link/codes), made with
        `secrets`; it ends the account's older one. Of the code only its
        sha256 is kept, with the account and when it stops holding. The name
        of a link the account holds is brought up to date. None where `allow`
        - the account's codes of the hour - has no room; else the code, when
        it stops holding and the handle the account holds now ("" for
        none)."""
        if not allow():
            return None
        until = now + LINK_CODE_MINUTES * 60
        with self.lock:
            db = self._db()
            try:
                with db:
                    while True:
                        code = "".join(secrets.choice(LINK_CODE_LETTERS) for _ in range(6))
                        digest = hashlib.sha256(code.encode("ascii")).hexdigest()
                        if not db.execute("SELECT 1 FROM link_codes WHERE code_hash = ? AND until > ?",
                                          (digest, now)).fetchone():
                            break
                    db.execute("INSERT OR REPLACE INTO link_codes (discord_id, discord_name, code_hash, until)"
                               " VALUES (?, ?, ?, ?)", (discord_id, discord_name, digest, until))
                    db.execute("UPDATE links SET discord_name = ? WHERE discord_id = ? AND until IS NULL",
                               (discord_name, discord_id))
                    row = db.execute("SELECT handle FROM links WHERE discord_id = ? AND until IS NULL",
                                     (discord_id,)).fetchone()
            finally:
                db.close()
        return {"code": code, "expires": until, "handle": row["handle"] if row else ""}

    def link(self, code, handle, now):
        """POST /v1/link: binds the account whose live code `code` is to
        `handle`, and uses the code up. ("code", None) where no live code is
        so - wrong, used or over - and ("taken", None) where the handle is
        linked to another account. Else (how, the link as link_state has it):
        "linked", "moved" where the account held another handle - that link
        ends - or "again" where it held this one already."""
        digest = hashlib.sha256(code.encode("ascii")).hexdigest()
        key = handle.lower()
        with self.lock:
            db = self._db()
            try:
                with db:
                    owner = db.execute("SELECT discord_id, discord_name FROM link_codes WHERE code_hash = ?"
                                       " AND until > ?", (digest, now)).fetchone()
                    if owner is None:
                        return "code", None
                    holder = db.execute("SELECT id, discord_id FROM links WHERE handle_key = ? AND until IS NULL",
                                        (key,)).fetchone()
                    if holder is not None and holder["discord_id"] != owner["discord_id"]:
                        return "taken", None
                    db.execute("DELETE FROM link_codes WHERE discord_id = ?", (owner["discord_id"],))
                    if holder is not None:
                        how = "again"
                        db.execute("UPDATE links SET discord_name = ? WHERE id = ?", (owner["discord_name"],
                                                                                     holder["id"]))
                    else:
                        how = "moved" if db.execute("UPDATE links SET until = ? WHERE discord_id = ? AND until IS NULL",
                                                    (now, owner["discord_id"])).rowcount else "linked"
                        db.execute("INSERT INTO links (handle_key, handle, discord_id, discord_name, since)"
                                   " VALUES (?, ?, ?, ?, ?)", (key, handle, owner["discord_id"],
                                                               owner["discord_name"], now))
            finally:
                db.close()
        return how, self.link_state(handle)

    def link_state(self, handle):
        """GET /v1/link/<handle>: the handle's live link - the handle as
        Bedrock sent it when the link was made, the account's name, since
        when, and the handle's rep: the sums over every account it ever had,
        and their newest LINK_RECENT votes, newest first. None where the
        handle is not linked."""
        db = self._db()
        try:
            row = db.execute("SELECT l.*, " + LINK_REP_SQL + " FROM links l WHERE l.handle_key = ?"
                             " AND l.until IS NULL", (handle.lower(),)).fetchone()
            if row is None:
                return None
            votes = [vote for kept in db.execute(
                "SELECT recent FROM link_rep WHERE discord_id IN (SELECT discord_id FROM links WHERE handle_key = ?)",
                (row["handle_key"],)) for vote in json.loads(kept["recent"])]
        finally:
            db.close()
        votes.sort(key=lambda vote: vote["at"], reverse=True)
        return {"handle": row["handle"], "discord": row["discord_name"], "since": row["since"],
                "rep": {"plus": row["rep_plus"], "minus": row["rep_minus"]}, "recent": votes[:LINK_RECENT]}

    def unlink(self, by, value, now):
        """POST /v1/link/unlink: ends the live link of an account (by
        "discord_id") or of a handle (by "handle", a moderator frees it) - its
        history row is closed. The link that ended, {"handle", "discord_id"};
        None where there was none."""
        column, value = ("discord_id", value) if by == "discord_id" else ("handle_key", value.lower())
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT id, handle, discord_id FROM links WHERE %s = ? AND until IS NULL" % column,
                                     (value,)).fetchone()
                    if row is None:
                        return None
                    db.execute("UPDATE links SET until = ? WHERE id = ?", (now, row["id"]))
            finally:
                db.close()
        return {"handle": row["handle"], "discord_id": row["discord_id"]}

    def link_rep(self, discord_id, plus, minus, recent, now):
        """POST /v1/link/rep: an account's counts and newest votes as the bot
        has them, kept where the account is linked now, was linked before or
        holds a live code - whether it was kept. Else nothing is stored."""
        with self.lock:
            db = self._db()
            try:
                with db:
                    known = db.execute("SELECT 1 FROM links WHERE discord_id = ? UNION ALL SELECT 1 FROM link_codes"
                                       " WHERE discord_id = ? AND until > ? LIMIT 1",
                                       (discord_id, discord_id, now)).fetchone()
                    if known is None:
                        db.execute("DELETE FROM link_rep WHERE discord_id = ?", (discord_id,))
                        return False
                    db.execute("INSERT OR REPLACE INTO link_rep (discord_id, plus, minus, recent, updated)"
                               " VALUES (?, ?, ?, ?, ?)", (discord_id, plus, minus,
                                                           json.dumps(recent, ensure_ascii=False), now))
            finally:
                db.close()
        return True

    def link_discords(self):
        """GET /v1/link/discords: every account linked now or before, in the
        order they were first linked"""
        db = self._db()
        try:
            return [row[0] for row in db.execute("SELECT discord_id FROM links GROUP BY discord_id ORDER BY MIN(id)")]
        finally:
            db.close()

    # -- crew voice channels (CONTRACT_voice.md)

    def voice_jobs(self, now):
        """GET /v1/voice/jobs: what the bot is to do. "make": each live crew
        with a name whose handle is linked and that has no channel, the
        oldest first, as many as VOICE_LIVE_MOST - VOICE_TEST_MOST for test
        crews - leaves room for beside the channels there are, each with the
        account linked to its handle (the channel's owner); "end": each
        channel whose crew is no longer live, until the bot says it is gone"""
        self.end_crews(now)
        live = (now - CREW_ALIVE_GRACE,)
        db = self._db()
        try:
            have = {row[0]: row[1] for row in db.execute("SELECT test, COUNT(*) FROM crew_voice GROUP BY test")}
            make = []
            for test, most in ((0, VOICE_LIVE_MOST), (1, VOICE_TEST_MOST)):
                room = most - have.get(test, 0)
                if room > 0:
                    make += db.execute(
                        "SELECT crews.id, crews.name, crews.alive, crews.test, crews.posted, crews.rowid AS n,"
                        " l.discord_id FROM crews JOIN links l ON l.handle_key = lower(crews.handle) AND l.until IS NULL"
                        " WHERE " + CREW_LIVE + " AND crews.test = ? AND crews.name != ''"
                        " AND crews.id NOT IN (SELECT crew FROM crew_voice)"
                        " ORDER BY crews.posted, crews.rowid LIMIT ?", live + (test, room)).fetchall()
            end = db.execute("SELECT crew, channel FROM crew_voice WHERE crew NOT IN (SELECT id FROM crews WHERE "
                             + CREW_LIVE + ") ORDER BY made, rowid", live).fetchall()
        finally:
            db.close()
        make.sort(key=lambda row: (row["posted"], row["n"]))
        return {"make": [{"crew": row["id"], "name": row["name"], "owner": row["discord_id"], "test": bool(row["test"]),
                          "ends": row["alive"] + CREW_ALIVE_GRACE} for row in make],
                "end": [{"crew": row["crew"], "channel": row["channel"]} for row in end]}

    def voice_made(self, number, channel, invite, now):
        """POST /v1/voice/<crew>/made: the bot made crew `number`'s channel
        and its invite. "gone" where the crew is not live, "made" where it
        has another channel, "taken" where the channel is another crew's;
        else None: kept - the same channel sent again too - owned by the
        account linked to the crew's handle now, and the crew's post is to
        name it (CrewMirror)"""
        self.end_crews(now)
        with self.lock:
            db = self._db()
            try:
                with db:
                    crew = db.execute("SELECT crews.test, l.discord_id FROM crews LEFT JOIN links l ON l.handle_key ="
                                      " lower(crews.handle) AND l.until IS NULL WHERE crews.id = ? AND " + CREW_LIVE,
                                      (number, now - CREW_ALIVE_GRACE)).fetchone()
                    if crew is None:
                        return "gone"
                    kept = db.execute("SELECT channel FROM crew_voice WHERE crew = ?", (number,)).fetchone()
                    if kept is not None:
                        return None if kept["channel"] == channel else "made"
                    if db.execute("SELECT 1 FROM crew_voice WHERE channel = ?", (channel,)).fetchone():
                        return "taken"
                    db.execute("INSERT INTO crew_voice (crew, channel, invite, owner, test, made) VALUES (?, ?, ?, ?, ?, ?)",
                               (number, channel, invite, crew["discord_id"] or "", crew["test"], now))
            finally:
                db.close()
        self.crew_news.set()
        return None

    def voice_gone(self, number, channel):
        """POST /v1/voice/<crew>/gone: crew `number`'s channel is deleted, or
        was gone already - forgotten; whether it was known"""
        with self.lock:
            db = self._db()
            try:
                with db:
                    return db.execute("DELETE FROM crew_voice WHERE crew = ? AND channel = ?",
                                      (number, channel)).rowcount == 1
            finally:
                db.close()

    def voice_edit_done(self, number, now):
        """The crew's post names its voice channel now - or was gone, or had
        no channel to go to: the edit is not tried again"""
        with self.lock:
            db = self._db()
            try:
                with db:
                    db.execute("UPDATE crew_voice SET edited = ?, edit_failing = NULL, edit_tries = 0, edit_next = NULL"
                               " WHERE crew = ?", (now, number))
            finally:
                db.close()

    def voice_edit_failed(self, number, now):
        """As crew_mirror_failed, for the edit of the crew's post that names
        its voice channel: seconds to the next try, None where it was given
        up after failing for CREW_MIRROR_GIVE_UP"""
        with self.lock:
            db = self._db()
            try:
                with db:
                    row = db.execute("SELECT edit_failing, edit_tries FROM crew_voice WHERE crew = ?",
                                     (number,)).fetchone()
                    if row is None:
                        return None
                    since = now if row["edit_failing"] is None else row["edit_failing"]
                    tries = row["edit_tries"] + 1
                    wait = min(2 ** min(tries - 1, 16), CREW_MIRROR_BACKOFF)
                    give_up = now - since >= CREW_MIRROR_GIVE_UP
                    db.execute("UPDATE crew_voice SET edit_failing = ?, edit_tries = ?, edit_next = ?, edited = ?"
                               " WHERE crew = ?", (since, tries, now + wait, now if give_up else None, number))
            finally:
                db.close()
        return None if give_up else wait

    def prune_links(self, now):
        """Codes that stopped holding go, and the rep of an account that was
        never linked and holds no live code - it came with a code that went
        unused; how many codes went"""
        with self.lock:
            db = self._db()
            try:
                with db:
                    gone = db.execute("DELETE FROM link_codes WHERE until <= ?", (now,)).rowcount
                    db.execute("DELETE FROM link_rep WHERE discord_id NOT IN (SELECT discord_id FROM links)"
                               " AND discord_id NOT IN (SELECT discord_id FROM link_codes)")
                    return gone
            finally:
                db.close()

    def tally(self, now, *names):
        """One more of each, today - and this hour, for the requests (req:)"""
        self.tally_many(now, [(name, 1) for name in names])

    def tally_many(self, now, counts):
        """As tally, n more of each (name, n) - a batch of rocks counts every
        rock; nothing where n is 0"""
        with self.lock:
            db = self._db()
            try:
                with db:
                    for name, n in counts:
                        if n < 1:
                            continue
                        db.execute("INSERT INTO counters VALUES (?, ?, ?)"
                                   " ON CONFLICT (day, name) DO UPDATE SET count = count + excluded.count",
                                   (utc_day(now), name, n))
                        if name.startswith("req:"):
                            db.execute("INSERT INTO hourly VALUES (?, ?, ?)"
                                       " ON CONFLICT (hour, name) DO UPDATE SET count = count + excluded.count",
                                       (utc_hour(now), name, n))
            finally:
                db.close()

    def first_today(self, what, token, now):
        """Whether `token` is new today for `what` (clients, senders) - in
        memory only, so how many asked can be counted without keeping who"""
        with self.salt_lock:
            seen = self.seen.setdefault((what, utc_day(now)), set())
            if token in seen:
                return False
            seen.add(token)
            return True

    def counters(self, since_day):
        db = self._db()
        try:
            out = collections.defaultdict(dict)
            for row in db.execute("SELECT day, name, count FROM counters WHERE day >= ? ORDER BY day, name",
                                  (since_day,)):
                out[row["day"]][row["name"]] = row["count"]
            return dict(out)
        finally:
            db.close()

    def count(self):
        db = self._db()
        try:
            return db.execute("SELECT COUNT(*) FROM observations").fetchone()[0]
        finally:
            db.close()

    def rock_count(self):
        db = self._db()
        try:
            return db.execute("SELECT COUNT(*) FROM rocks").fetchone()[0]
        finally:
            db.close()

    def feedback_count(self):
        db = self._db()
        try:
            return db.execute("SELECT COUNT(*) FROM feedback").fetchone()[0]
        finally:
            db.close()

    def stats(self, now, days):
        """What the admin view draws (GET /v1/stats): the counters by day and
        the requests by hour, the readings and quotes that came in by day, and
        each station's state with how often it was read - counts, never who"""
        since = now - days * 86400
        db = self._db()
        try:
            counters = collections.defaultdict(dict)
            for row in db.execute("SELECT day, name, count FROM counters WHERE day >= ?", (utc_day(since),)):
                counters[row["day"]][row["name"]] = row["count"]
            hours = collections.defaultdict(dict)
            for row in db.execute("SELECT hour, name, count FROM hourly WHERE hour >= ?",
                                  (utc_hour(now - HOURLY_DAYS * 86400),)):
                hours[row["hour"]][row["name"]] = row["count"]
            came_in = {}
            for row in db.execute(
                    "SELECT strftime('%Y-%m-%d', received, 'unixepoch') AS day, COUNT(*) AS readings,"
                    " COUNT(method) AS quotes, SUM(plausible = 0) AS implausible FROM observations"
                    " WHERE received >= ? GROUP BY day", (since,)):
                came_in[row["day"]] = {"readings": row["readings"], "quotes": row["quotes"],
                                       "implausible": row["implausible"]}
            read = {}
            for row in db.execute(
                    "SELECT station, MAX(known) AS known, COUNT(*) AS readings, COUNT(method) AS quotes,"
                    " MAX(observed) AS last FROM observations WHERE received >= ? GROUP BY station", (since,)):
                read[row["station"]] = {"known": bool(row["known"]), "readings": row["readings"],
                                        "quotes": row["quotes"], "last": row["last"]}
            total = db.execute("SELECT COUNT(*), COUNT(method), COUNT(DISTINCT station) FROM observations").fetchone()
        finally:
            db.close()
        return {"generated": now, "days": days, "hourly_days": HOURLY_DAYS, "counters": dict(counters),
                "hours": dict(hours), "came_in": came_in, "read": read, "stations": self.stations(now),
                "totals": {"observations": total[0], "quotes": total[1], "stations": total[2]}}

    def prune(self, now):
        """Readings, rocks and messages lose their sender's token after
        SOURCE_HOURS, a debug folder's zip goes after FEEDBACK_DEBUG_DAYS,
        counters go after COUNTER_DAYS and the hourly ones after HOURLY_DAYS,
        only today's and yesterday's salt stay, and only today's tokens seen;
        crews end and go as prune_crews has it, link codes as prune_links"""
        self.prune_crews(now)
        self.prune_links(now)
        with self.lock:
            db = self._db()
            try:
                with db:
                    db.execute("UPDATE observations SET source = NULL WHERE source IS NOT NULL AND received < ?",
                               (now - SOURCE_HOURS * 3600,))
                    db.execute("UPDATE rocks SET source = NULL WHERE source IS NOT NULL AND received < ?",
                               (now - SOURCE_HOURS * 3600,))
                    db.execute("UPDATE feedback SET source = NULL WHERE source IS NOT NULL AND received < ?",
                               (now - SOURCE_HOURS * 3600,))
                    # a debug folder's zip goes after its days, the file and what its message says of
                    # it - the message stays - and a token that was not used in time holds no more
                    old = db.execute("SELECT id FROM feedback WHERE debug_size IS NOT NULL AND debug_received < ?",
                                     (now - FEEDBACK_DEBUG_DAYS * 86400,)).fetchall()
                    for row in old:
                        try:
                            os.remove(self.debug_path(row["id"]))
                        except FileNotFoundError:
                            pass
                        except OSError as e:      # still there: the next prune tries again
                            sys.stderr.write("prune: %s\n" % e)
                            continue
                        db.execute("UPDATE feedback SET debug_size = NULL, debug_sha256 = NULL, debug_received = NULL"
                                   " WHERE id = ?", (row["id"],))
                    db.execute("UPDATE feedback SET upload_hash = NULL, upload_until = NULL"
                               " WHERE upload_hash IS NOT NULL AND upload_until < ?", (now,))
                    db.execute("DELETE FROM counters WHERE day < ?", (utc_day(now - COUNTER_DAYS * 86400),))
                    db.execute("DELETE FROM hourly WHERE hour < ?", (utc_hour(now - HOURLY_DAYS * 86400),))
            finally:
                db.close()
        # ...nor does what a zip left behind on its way in, when the service was stopped under it
        try:
            parts = [name for name in os.listdir(self.debug_folder) if name.endswith(".part")]
        except OSError:           # no zip has come yet
            parts = []
        for name in parts:
            try:
                if os.path.getmtime(os.path.join(self.debug_folder, name)) < now - FEEDBACK_UPLOAD_MINUTES * 60:
                    os.remove(os.path.join(self.debug_folder, name))
            except OSError:
                pass
        keep = {utc_day(now), utc_day(now - 86400)}
        with self.salt_lock:
            for day in [d for d in self.salts if d not in keep]:
                del self.salts[day]
            for key in [k for k in self.seen if k[1] != utc_day(now)]:
                del self.seen[key]

    # -- handing out

    def stations(self, now):
        """Each known station's state: from its readings of the last
        CONSENSUS_SECONDS where there are any (fresh), else its newest within
        STATION_DAYS; confirmed once another sender saw the same in that time.
        Where that reading has the capacity only - the line under it was not
        read, at Levski in 20 of 125 readings by 1 November 2026 - the
        workload is the one the capacity gives (LEVEL_FROM), and
        workload_read says so."""
        db = self._db()
        try:
            rows = db.execute(
                "SELECT id, station, capacity, workload, observed, source FROM observations"
                " WHERE known = 1 AND plausible = 1 AND observed >= ?"
                " AND (capacity IS NOT NULL OR workload IS NOT NULL) ORDER BY observed, id",
                (now - STATION_DAYS * 86400,)).fetchall()
            counts = {row["station"]: (row["seen"], row["quotes"]) for row in db.execute(
                "SELECT station, COUNT(*) AS seen, COUNT(method) AS quotes FROM observations"
                " WHERE known = 1 AND plausible = 1 AND observed >= ? GROUP BY station", (now - 86400,))}
        finally:
            db.close()
        by_station = collections.defaultdict(list)
        for row in rows:
            by_station[row["station"]].append(row)
        out = []
        for name in sorted(by_station):
            readings = by_station[name]
            recent = [r for r in readings if r["observed"] >= now - CONSENSUS_SECONDS]
            if recent:
                newest = {}
                for r in recent:    # in time order: each sender's last one stays
                    newest[r["source"] or "#%d" % r["id"]] = r
                state = consensus(list(newest.values()))
            else:
                last = readings[-1]
                state = {"capacity": last["capacity"], "workload": last["workload"], "observed": last["observed"],
                         "sources": 0, "confirmed": False}
            seen, quotes = counts.get(name, (0, 0))
            workload, read = state["workload"], state["workload"] is not None
            if not read and state["capacity"] is not None:
                workload = level_of(state["capacity"])
            out.append({"station": name, "capacity": state["capacity"], "workload": workload,
                        "workload_read": read,
                        "observed": state["observed"], "fresh": bool(recent), "sources": state["sources"],
                        "confirmed": state["confirmed"], "seen_24h": seen, "quotes_24h": quotes})
        return out

    def quotes(self, now, days, station=None):
        """The plausible quotes of known stations in the last `days`, the newest first"""
        db = self._db()
        try:
            sql = ("SELECT id, station, observed, capacity, workload, method, cost, seconds, game, bedrock"
                   " FROM observations WHERE method IS NOT NULL AND known = 1 AND plausible = 1 AND observed >= ?")
            args = [now - days * 86400]
            if station is not None:
                sql += " AND station = ?"
                args.append(station)
            sql += " ORDER BY observed DESC LIMIT ?"
            args.append(QUOTES_MAX)
            rows = db.execute(sql, args).fetchall()
            items = self._items(db, [row["id"] for row in rows])
        finally:
            db.close()
        return [{"station": row["station"], "observed": row["observed"], "capacity": row["capacity"],
                 "workload": row["workload"], "method": row["method"], "cost": row["cost"],
                 "seconds": row["seconds"], "game": row["game"], "bedrock": row["bedrock"],
                 "items": items[row["id"]]} for row in rows]

    @staticmethod
    def _items(db, ids):
        items = collections.defaultdict(list)
        for start in range(0, len(ids), 500):
            part = ids[start:start + 500]
            for it in db.execute(
                    "SELECT observation, material, quantity, quality, yield FROM quote_items"
                    " WHERE observation IN (%s) ORDER BY observation, position" % ",".join("?" * len(part)), part):
                items[it["observation"]].append({"material": it["material"], "quantity": it["quantity"],
                                                 "quality": it["quality"], "yield": it["yield"]})
        return items

    def export_csv(self):
        """Every reading kept, for anyone to work with - with whether it was
        taken as plausible, never with who sent it"""
        db = self._db()
        try:
            items = collections.defaultdict(list)
            for it in db.execute("SELECT observation, material, quantity, quality, yield FROM quote_items"
                                 " ORDER BY observation, position"):
                items[it["observation"]].append([it["material"], it["quantity"], it["quality"], it["yield"]])
            out = io.StringIO()
            w = csv.writer(out, lineterminator="\n")
            w.writerow(["observed", "station", "known", "plausible", "reason", "capacity", "workload", "method",
                        "cost", "seconds", "items", "game", "channel", "bedrock"])
            for row in db.execute("SELECT * FROM observations ORDER BY observed, id"):
                w.writerow([row["observed"], row["station"], row["known"], row["plausible"], row["reason"] or "",
                            row["capacity"], row["workload"], row["method"], row["cost"], row["seconds"],
                            json.dumps(items[row["id"]]) if row["id"] in items else "",
                            row["game"], row["channel"], row["bedrock"]])
            return out.getvalue()
        finally:
            db.close()

    # -- for whoever runs it

    def rocks_csv(self, out):
        """Every rock kept, as CSV into `out`, for whoever runs the service -
        with what did not fit, never who sent it; how many rocks"""
        db = self._db()
        try:
            w = csv.writer(out, lineterminator="\n")
            w.writerow(["id", "received", "observed", "bedrock", "game", "channel", "session", "sender_nth", "ore",
                        "mass", "scu", "resistance", "printed", "instability", "range_m", "ship", "place", "parts",
                        "implausible"])
            n = 0
            for row in db.execute("SELECT * FROM rocks ORDER BY id"):
                w.writerow([row["id"], utc_iso(row["received"]), utc_iso(row["observed"]), row["bedrock"],
                            row["game"], row["channel"], row["session"], row["sender_nth"], row["ore"],
                            _figure(row["mass"]),
                            _figure(row["scu"]), _figure(row["resistance"]), row["printed"],
                            _figure(row["instability"]), row["range_m"], row["ship"], row["place"],
                            parts_text(row["parts"]), row["implausible"]])
                n += 1
            return n
        finally:
            db.close()

    def feedback_csv(self, out):
        """Every message kept, the newest first, as CSV into `out`, for
        whoever runs the service - with the install's number and the name
        where it has them, and the bytes of its debug folder's zip where one
        came, never a token; how many messages"""
        db = self._db()
        try:
            w = csv.writer(out, lineterminator="\n")
            w.writerow(["id", "received", "install", "name", "text", "version", "game", "channel", "os",
                        "debug_size"])
            n = 0
            for row in db.execute("SELECT * FROM feedback ORDER BY id DESC"):
                w.writerow([row["id"], utc_iso(row["received"]), row["install"], row["name"], row["text"],
                            row["version"], row["game"], row["channel"], row["os"], row["debug_size"]])
                n += 1
            return n
        finally:
            db.close()

    def feedback_stats(self, now, days):
        """The feedback for the admin view, which goes out with the stats
        (GET /v1/stats): the newest FEEDBACK_STATS_NEWEST messages, the newest
        first - each with its number, the install's and the name where the
        player gave one, and the bytes of its debug folder's zip where one
        came, never a token - how many came in each of the last `days` days,
        and how many are kept"""
        db = self._db()
        try:
            messages = [dict(row) for row in db.execute(
                "SELECT id, received, install, name, text, version, game, channel, os, debug_size FROM feedback"
                " ORDER BY id DESC LIMIT ?", (FEEDBACK_STATS_NEWEST,))]
            came_in = {row["day"]: {"messages": row["messages"]} for row in db.execute(
                "SELECT strftime('%Y-%m-%d', received, 'unixepoch') AS day, COUNT(*) AS messages FROM feedback"
                " WHERE received >= ? GROUP BY day", (now - days * 86400,))}
            kept = db.execute("SELECT COUNT(*) FROM feedback").fetchone()[0]
        finally:
            db.close()
        return {"messages": messages, "came_in": came_in, "totals": {"messages": kept}}

    def purge(self, since, until, station=None, implausible_only=False, really=False):
        """The readings observed from `since` to `until` (UTC seconds), of one
        station or all, all of them or the implausible ones: how many, and
        with `really` they are taken out"""
        where = "observed >= ? AND observed <= ?"
        args = [since, until]
        if station:
            where += " AND station = ?"
            args.append(station)
        if implausible_only:
            where += " AND plausible = 0"
        with self.lock:
            db = self._db()
            try:
                with db:
                    found = db.execute("SELECT COUNT(*) FROM observations WHERE " + where, args).fetchone()[0]
                    if really and found:
                        db.execute("DELETE FROM quote_items WHERE observation IN (SELECT id FROM observations WHERE "
                                   + where + ")", args)
                        db.execute("DELETE FROM observations WHERE " + where, args)
                return found
            finally:
                db.close()

    def rejudge(self, now, really=False):
        """The implausible readings judged again by the rules as they stand
        (judge, ranges): how many there are and how many would pass, and with
        `really` those are taken as plausible - after a rule was found too
        strict. The day's counters keep what they counted."""
        ranges = self.ranges(now)
        db = self._db()
        try:
            rows = db.execute("SELECT * FROM observations WHERE plausible = 0 ORDER BY id").fetchall()
            items = collections.defaultdict(list)
            for item in db.execute("SELECT * FROM quote_items WHERE observation IN"
                                   " (SELECT id FROM observations WHERE plausible = 0) ORDER BY observation, position"):
                items[item["observation"]].append({"material": item["material"], "quantity": item["quantity"],
                                                   "quality": item["quality"], "yield": item["yield"]})
        finally:
            db.close()
        passing = []
        for row in rows:
            quote = None
            if row["method"]:
                quote = {"method": row["method"], "cost": row["cost"], "seconds": row["seconds"],
                         "items": items[row["id"]]}
            report = {"station": row["station"], "capacity": row["capacity"], "workload": row["workload"],
                      "quote": quote}
            if not judge(report, ranges):
                passing.append(row["id"])
        if really and passing:
            with self.lock:
                db = self._db()
                try:
                    with db:
                        db.executemany("UPDATE observations SET plausible = 1, reason = NULL WHERE id = ?",
                                       [(i,) for i in passing])
                finally:
                    db.close()
        return len(rows), len(passing)

    def backup(self, target):
        """A consistent copy while the service runs (SQLite's online backup)"""
        src = self._db()
        dst = sqlite3.connect(target)
        try:
            src.backup(dst)
        finally:
            dst.close()
            src.close()


# ---------------------------------------------------------------- the limit

class Limiter:
    """Reports per address and from everyone over the last hour, in memory,
    the address salted and hashed with a salt that dies with the process"""

    def __init__(self, per_address, overall):
        self.per_address = per_address
        self.overall = overall
        self.salt = secrets.token_bytes(16)
        self.lock = threading.Lock()
        self.seen = {}
        self.everyone = collections.deque()

    def allow(self, address, now, n=1):
        """Whether n more fit into the last hour - a report, or the rocks of
        a batch - and if so, they are counted"""
        key = hashlib.sha256(self.salt + address.encode("utf-8", "replace")).digest()
        hour = now - 3600
        with self.lock:
            while self.everyone and self.everyone[0] <= hour:
                self.everyone.popleft()
            times = self.seen.setdefault(key, collections.deque())
            while times and times[0] <= hour:
                times.popleft()
            if len(times) + n > self.per_address or len(self.everyone) + n > self.overall:
                return False
            times.extend([now] * n)
            self.everyone.extend([now] * n)
            if len(self.seen) > 10000:
                for k in [k for k, v in self.seen.items() if not v or v[-1] <= hour]:
                    del self.seen[k]
            return True


class FeedbackLimiter:
    """Messages per address over the last hour and the last day, and from
    everyone over the last day - in memory, the address salted and hashed as
    Limiter's. A message is counted where all three have room for it, or not
    at all."""

    def __init__(self, per_hour, per_day, overall):
        self.per_hour = per_hour
        self.per_day = per_day
        self.overall = overall
        self.salt = secrets.token_bytes(16)
        self.lock = threading.Lock()
        self.seen = {}
        self.everyone = collections.deque()

    def allow(self, address, now):
        """Whether one more fits, and if so, it is counted"""
        key = hashlib.sha256(self.salt + address.encode("utf-8", "replace")).digest()
        hour, day = now - 3600, now - 86400
        with self.lock:
            while self.everyone and self.everyone[0] <= day:
                self.everyone.popleft()
            times = self.seen.get(key, collections.deque())
            while times and times[0] <= day:
                times.popleft()
            if (sum(1 for t in times if t > hour) >= self.per_hour or len(times) >= self.per_day
                    or len(self.everyone) >= self.overall):
                return False
            times.append(now)
            self.everyone.append(now)
            self.seen[key] = times
            if len(self.seen) > 10000:
                for k in [k for k, v in self.seen.items() if not v or v[-1] <= day]:
                    del self.seen[k]
            return True


def debug_limit():
    """The zips' limit: FEEDBACK_DEBUG_PER_DAY from one address, by the day
    alone - and for everyone together it is their bytes that count
    (FEEDBACK_DEBUG_TOTAL), not how many"""
    return FeedbackLimiter(FEEDBACK_DEBUG_PER_DAY, FEEDBACK_DEBUG_PER_DAY, sys.maxsize)


class Misfits:
    """The readings that did not fit over the last hour, per install and per
    address - in memory, salted and hashed with a salt that dies with the
    process: where either reaches MISFITS_PER_HOUR, its reports are refused
    for MISFIT_HOLD_SECONDS"""

    def __init__(self, per_hour=MISFITS_PER_HOUR, hold=MISFIT_HOLD_SECONDS):
        self.per_hour = per_hour
        self.hold = hold
        self.salt = secrets.token_bytes(16)
        self.lock = threading.Lock()
        self.seen = {}
        self.until = {}

    def _key(self, who):
        return hashlib.sha256(self.salt + who.encode("utf-8", "replace")).digest()

    def add(self, keys, now):
        hour = now - 3600
        with self.lock:
            for key in map(self._key, keys):
                times = self.seen.setdefault(key, collections.deque())
                while times and times[0] <= hour:
                    times.popleft()
                times.append(now)
                if len(times) >= self.per_hour:
                    self.until[key] = now + self.hold
                    times.clear()
            if len(self.seen) > 10000 or len(self.until) > 10000:
                for k in [k for k, v in self.seen.items() if not v or v[-1] <= hour]:
                    del self.seen[k]
                for k in [k for k, t in self.until.items() if t <= now]:
                    del self.until[k]

    def held(self, keys, now):
        with self.lock:
            return any(self.until.get(key, 0) > now for key in map(self._key, keys))


# ---------------------------------------------------------------- the service

class Handler(BaseHTTPRequestHandler):
    server_version = "bedrock-api"
    sys_version = ""
    store = None
    limiter = None
    rock_limiter = None
    rock_count_limiter = None
    feedback_limiter = None
    debug_limiter = None
    misfits = None
    crew_limiter = None          # posts: an hour and a day from one address, a day from everyone
    crew_report_limiter = None   # reports: a day from one address
    link_limiter = None          # POST /v1/link: an hour from one address, before the code is looked at
    link_code_limiter = None     # codes: an hour for one Discord account

    def log_request(self, code="-", size="-"):
        # the bot asks for its voice jobs every VOICE_POLL_SECONDS: a 200 to that is no news for the log
        if code == 200 and self.command in ("GET", "HEAD") and self._route() == "/v1/voice/jobs":
            return
        super().log_request(code, size)

    def log_message(self, fmt, *args):
        # the request and the answer, never the address or the agent - nor the handle a link is asked for
        line = LINK_LOGGED.sub(r"\1<handle>", fmt % args)
        sys.stderr.write("%s %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), line))

    def _route(self):
        path = urlsplit(self.path).path
        if not path.startswith(PREFIX + "/"):
            return None
        return path[len(PREFIX):]

    def _send(self, code, payload, kind="application/json; charset=utf-8"):
        body = payload if isinstance(payload, bytes) else json.dumps(payload, separators=(",", ":")).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _fail(self, code, why):
        self._send(code, {"ok": False, "error": why})

    def _install(self):
        number = (self.headers.get("X-Bedrock-Install") or "").strip().lower()
        return number if INSTALL.match(number) else None

    def _who(self, address):
        """Whom to count a request as: its install, by the number it sends,
        else its address"""
        install = self._install()
        return "install:" + install if install else address

    def _count(self, now, route):
        """The request, counted: what it asked for, the Bedrock version and
        platform its User-Agent names, and - for the stations - whether this
        install asked already today (by the senders' token, in memory only).
        Only what came through nginx (X-Real-IP): the container's own health
        check and the admin view are no players."""
        address = self.headers.get("X-Real-IP")
        if not address:
            return
        method = "GET" if self.command == "HEAD" else self.command
        names = ["req:" + ROUTE_NAMES.get((method, route), "other")]
        agent = AGENT.match(self.headers.get("User-Agent", ""))
        if agent:
            names += ["agent:" + agent.group(1), "platform:" + agent.group(2).lower()]
        else:
            names.append("agent:other")
        if route == "/v1/refinery/stations" and self.store.first_today(
                "clients", self.store.source(self._who(address), now), now):
            names.append("clients")
        try:
            self.store.tally(now, *names)
        except sqlite3.Error as e:    # a count never stands in the way of an answer
            sys.stderr.write("count: %s\n" % e)

    def do_GET(self):
        now = int(time.time())
        route = self._route()
        query = parse_qs(urlsplit(self.path).query)
        if route == "/v1/stats":
            # the admin view's, asked from inside the containers' network:
            # whatever comes through nginx carries X-Real-IP, and is not told
            # this exists
            if self.headers.get("X-Real-IP"):
                return self._fail(404, "not found")
            try:
                days = int(query.get("days", ["90"])[0])
            except ValueError:
                return self._fail(400, "days is not a number")
            days = max(1, min(COUNTER_DAYS, days))
            # ...and the feedback and the crews go out with them
            return self._send(200, dict(self.store.stats(now, days), feedback=self.store.feedback_stats(now, days),
                                        crews=self.store.crew_stats(now, days)))
        zipped = DEBUG_FILE_ROUTE.match(route or "")
        # GET /v1/link/discords is the bot's, with its secret (X-Bedrock-Bot); without it, it is the link of a
        # handle "discords", as any other name there. GET /v1/voice/jobs is the bot's too; without the secret it
        # is not there
        bot = route in ("/v1/link/discords", "/v1/voice/jobs") and self._bot()
        linked = None if bot else LINK_ROUTE.match(route or "")
        self._count(now, "/v1/feedback/<id>/debug.zip" if zipped else "/v1/link/<handle>" if linked
                    else None if route == "/v1/voice/jobs" and not bot else route)
        if zipped:
            return self._debug_zip(int(zipped.group(1)))
        if bot and route == "/v1/voice/jobs":
            return self._crew_send(200, dict({"ok": True}, **self.store.voice_jobs(now)))
        if bot:
            return self._crew_send(200, {"ok": True, "discords": self.store.link_discords()})
        if linked:
            return self._link_state(linked.group(1))
        if route == "/v1/health":
            today = self.store.counters(utc_day(now)).get(utc_day(now), {})
            return self._send(200, {"ok": True, "version": API_VERSION, "observations": self.store.count(),
                                    "rocks": self.store.rock_count(),
                                    "feedback": self.store.feedback_count(),
                                    "feedback_debug": self.store.debug_count(),
                                    "crews": self.store.crews_live(now),
                                    "today": {name: today.get(name, 0) for name in
                                              ("accepted", "duplicate", "implausible", "limited", "held",
                                               "rejected")}})
        if route == "/v1/crews":
            # the live crews, for every Bedrock's Community page; the test crews to test requests alone
            return self._crew_send(200, {"ok": True, "generated": now, "crews": self.store.crews(now, self._test())})
        if route == "/v1/refinery/stations":
            return self._send(200, {"generated": now, "days": STATION_DAYS, "window": CONSENSUS_SECONDS,
                                    "stations": self.store.stations(now)})
        if route == "/v1/refinery/quotes":
            try:
                days = int(query.get("days", ["14"])[0])
            except ValueError:
                return self._fail(400, "days is not a number")
            days = max(1, min(QUOTE_DAYS_MAX, days))
            station = query.get("station", [None])[0]
            if station is not None and not NAME.match(station):
                return self._fail(400, "station is not in the expected form")
            return self._send(200, {"generated": now, "days": days,
                                    "quotes": self.store.quotes(now, days, station)})
        if route == "/v1/refinery/export.csv":
            return self._send(200, self.store.export_csv().encode("utf-8"), "text/csv; charset=utf-8")
        if route == "/v1/rocks/export.csv":
            # the operator's, like /v1/stats: through nginx it is not there
            if self.headers.get("X-Real-IP"):
                return self._fail(404, "not found")
            out = io.StringIO()
            self.store.rocks_csv(out)
            return self._send(200, out.getvalue().encode("utf-8"), "text/csv; charset=utf-8")
        if route == "/v1/feedback/export.csv":
            # the operator's as well
            if self.headers.get("X-Real-IP"):
                return self._fail(404, "not found")
            out = io.StringIO()
            self.store.feedback_csv(out)
            return self._send(200, out.getvalue().encode("utf-8"), "text/csv; charset=utf-8")
        return self._fail(404, "not found")

    do_HEAD = do_GET

    def _debug_zip(self, number):
        """GET /v1/feedback/<id>/debug.zip: the zip that came with message
        `number`, for the operator, like the export - through nginx it is not
        there. Handed out in pieces, not read whole."""
        if self.headers.get("X-Real-IP"):
            return self._fail(404, "not found")
        if self.store.debug_size(number) is None:
            return self._fail(404, "no debug folder")
        try:
            zipped = open(self.store.debug_path(number), "rb")
        except OSError:
            return self._fail(404, "no debug folder")
        with zipped:
            self.send_response(200)
            self.send_header("Content-Type", "application/zip")
            self.send_header("Content-Length", str(os.fstat(zipped.fileno()).st_size))
            self.send_header("Content-Disposition", 'attachment; filename="bedrock-feedback-%d.zip"' % number)
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            if self.command != "HEAD":
                for piece in iter(lambda: zipped.read(1024 * 1024), b""):
                    self.wfile.write(piece)
        return None

    def do_POST(self):
        now = int(time.time())
        route = self._route()
        crew = CREW_ROUTE.match(route or "")
        if crew or route == "/v1/crews":
            self._count(now, "/v1/crews/<id>/" + crew.group(2) if crew else route)
            return self._crew_post(now, crew)
        if route == "/v1/link":
            self._count(now, route)
            return self._link_post(now)
        if route in LINK_BOT_ROUTES:
            # the bot's, with its secret; without it - or without the file - as a route that is not there
            if not self._bot():
                self._count(now, None)
                return self._fail(404, "not found")
            self._count(now, route)
            return self._link_bot(now, route)
        voice = VOICE_ROUTE.match(route or "")
        if voice:
            # the bot's as well
            if not self._bot():
                self._count(now, None)
                return self._fail(404, "not found")
            self._count(now, "/v1/voice/<crew>/" + voice.group(2))
            return self._voice(now, voice.group(1), voice.group(2))
        upload = DEBUG_ROUTE.match(route or "")
        self._count(now, "/v1/feedback/<id>/debug" if upload else route)
        # a refinery reading comes alone, the rocks in batches, a message with its 4000 characters,
        # and a bug report's debug folder as a zip
        largest = FEEDBACK_DEBUG_MAX if upload else {
            "/v1/refinery/observations": MAX_BODY, "/v1/rocks/observations": MAX_ROCK_BODY,
            "/v1/feedback": MAX_FEEDBACK_BODY}.get(route)
        if largest is None:
            return self._fail(404, "not found")
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            return self._fail(411, "length required")
        if length < 0 or length > largest:
            return self._fail(413, "too large")
        if upload:
            return self._debug(now, int(upload.group(1)), length)
        if self.headers.get("Content-Type", "").split(";")[0].strip().lower() != "application/json":
            return self._fail(415, "send application/json")
        # nginx puts the address it saw here; the service is reachable from
        # the containers' network only
        address = self.headers.get("X-Real-IP") or self.client_address[0]
        # held back by its install's number and by its address: a number is
        # easily made up
        install = self._install()
        misfit = [address] + (["install:" + install] if install else [])
        if route == "/v1/feedback":
            return self._feedback(now, address, install, length)
        if route == "/v1/rocks/observations":
            return self._rocks(now, address, misfit, length)
        if self.misfits.held(misfit, now):
            self.store.tally(now, "held")
            return self._fail(429, "too many readings that did not fit, try again in a few minutes")
        if not self.limiter.allow(address, now):
            self.store.tally(now, "limited")
            return self._fail(429, "too many reports, try again later")
        raw = self.rfile.read(length)
        try:
            report = validate(json.loads(raw.decode("utf-8")), now)
        except (UnicodeDecodeError, json.JSONDecodeError):
            self.misfits.add(misfit, now)
            self.store.tally(now, "rejected", "rejected:json")
            return self._fail(400, "not JSON")
        except Invalid as e:
            self.misfits.add(misfit, now)
            self.store.tally(now, "rejected", "rejected:" + e.code)
            return self._fail(400, str(e))
        source = self.store.source(address, now)
        if self.store.readings_by(source, report["station"], now) >= STATION_READINGS_PER_HOUR:
            self.store.tally(now, "limited")
            return self._fail(429, "too many readings of this station, try again later")
        reason = judge(report, self.store.ranges(now))
        stored = self.store.add(report, now, source, reason)
        if reason and stored:
            self.misfits.add(misfit, now)
        names = [("implausible" if reason else "accepted") if stored else "duplicate"]
        if self.store.first_today("senders", self.store.source(self._who(address), now), now):
            names.append("senders")
        self.store.tally(now, *names)
        # whether it was taken as plausible is not said: that would teach a
        # forger what passes
        return self._send(201 if stored else 200, {"ok": True, "stored": stored})

    def _rocks(self, now, address, misfit, length):
        """A batch of rocks (POST /v1/rocks/observations), kept whole where it
        fits the format; a rock whose figures do not fit together is marked
        (judge_rock), and the sender is neither told nor held back for it"""
        if self.misfits.held(misfit, now):
            self.store.tally(now, "rocks:held")
            return self._fail(429, "too many readings that did not fit, try again in a few minutes")
        if not self.rock_limiter.allow(address, now):
            self.store.tally(now, "rocks:limited")
            return self._fail(429, "too many reports, try again later")
        raw = self.rfile.read(length)
        try:
            batch = validate_rocks(json.loads(raw.decode("utf-8")), now)
        except (UnicodeDecodeError, json.JSONDecodeError, RecursionError):   # the last: nested too deep to parse
            self.misfits.add(misfit, now)
            self.store.tally(now, "rocks:rejected", "rocks:rejected:json")
            return self._fail(400, "not JSON")
        except Invalid as e:
            self.misfits.add(misfit, now)
            self.store.tally(now, "rocks:rejected", "rocks:rejected:" + e.code)
            return self._fail(400, str(e))
        # ...and the rocks in it, counted as rocks: a batch of fifty is fifty
        if not self.rock_count_limiter.allow(address, now, len(batch["rocks"])):
            self.store.tally(now, "rocks:limited")
            return self._fail(429, "too many rocks, try again later")
        reasons = [judge_rock(rock) for rock in batch["rocks"]]
        new = self.store.add_rocks(batch, now, self.store.source(address, now), reasons)
        stored = sum(new)
        counts = [("rocks:accepted", sum(1 for n, r in zip(new, reasons) if n and not r)),
                  ("rocks:implausible", sum(1 for n, r in zip(new, reasons) if n and r)),
                  ("rocks:duplicate", len(new) - stored)]
        if self.store.first_today("rock-senders", self.store.source(self._who(address), now), now):
            counts.append(("rock-senders", 1))
        self.store.tally_many(now, counts)
        return self._send(201 if stored else 200, {"ok": True, "stored": stored, "duplicates": len(new) - stored})

    def _feedback(self, now, address, install, length):
        """A message from Bedrock's Feedback page (POST /v1/feedback). It is
        typed by a person and no reading: one that does not fit the format is
        turned down and counts against nobody (misfits), and an install held
        back for its readings can still write. Only a message that is kept
        counts against the limits - not one turned down, nor one kept
        already."""
        raw = self.rfile.read(length)
        try:
            message = validate_feedback(json.loads(raw.decode("utf-8")))
        except Invalid as e:
            self.store.tally(now, "feedback:rejected", "feedback:rejected:" + e.code)
            return self._fail(400, str(e))
        except (ValueError, RecursionError):   # not UTF-8, not JSON, nested too deep, a number too long to read
            self.store.tally(now, "feedback:rejected", "feedback:rejected:json")
            return self._fail(400, "not JSON")
        found = {}
        stored = self.store.add_feedback(message, now, self.store.tokens(address, now), install,
                                         lambda: self.feedback_limiter.allow(address, now), found)
        if stored is None:
            self.store.tally(now, "feedback:limited")
            return self._fail(429, "too many messages, try again later")
        names = ["feedback:accepted" if stored else "feedback:duplicate"]
        if self.store.first_today("feedback-senders", self.store.source(self._who(address), now), now):
            names.append("feedback-senders")
        answer = {"ok": True, "stored": stored}
        if message["debug"]:
            # A bug report that wants to send its debug folder after it: the answer says where to (the
            # message's number) and gives the token that lets the zip in - or that it is not taken. The
            # message is kept either way; one kept already is asked again, as its zip may not have come.
            token, why = self.store.debug_ticket(found["id"], message["debug"], now,
                                                 lambda: self.debug_limiter.allow(address, now))
            if token:
                answer.update(id=found["id"], upload=token)
            else:
                answer["debug"] = why
            names.append("debug:offered" if token else "debug:" + why)
        self.store.tally(now, *names)
        return self._send(201 if stored else 200, answer)

    def _body(self, length, out=None, digest=None):
        """The request's body, read to its end as it comes - into the file
        `out` and through `digest` where given, else dropped; whether all of
        it came. One that stands still for FEEDBACK_UPLOAD_STALL is let go."""
        self.connection.settimeout(FEEDBACK_UPLOAD_STALL)
        while length:
            try:
                piece = self.rfile.read(min(length, 256 * 1024))
            except OSError:
                return False
            if not piece:
                return False
            if out is not None:
                out.write(piece)
                digest.update(piece)
            length -= len(piece)
        return True

    def _turn_away(self, code, why, length):
        """A zip that is not let in: what is sent of it is read and dropped,
        then the answer given. Whoever sends it - nginx, with the whole zip
        in hand by then - is still writing: cut off there it may not get to
        read the answer, and Bedrock would be told 502 and not why."""
        if not self._body(length):
            self.close_connection = True      # broken off: nobody is there to be answered
            return None
        return self._fail(code, why)

    def _debug(self, now, number, length):
        """A bug report's debug folder (POST /v1/feedback/<id>/debug): a zip,
        let in by the token its message's answer gave (X-Bedrock-Upload), which
        is good for one try. It is written to a file beside the database as it
        comes, never held in memory whole, looked at without unpacking
        (check_zip), and kept as <id>.zip with its size and sha256. A zip
        turned down counts against nobody (misfits)."""
        if self.headers.get("Content-Type", "").split(";")[0].strip().lower() != "application/zip":
            return self._turn_away(415, "send application/zip", length)
        token = (self.headers.get("X-Bedrock-Upload") or "").strip().lower()
        why = self.store.debug_claim(number, token if UPLOAD.match(token) else None, length, now)
        if why:
            self.store.tally(now, "debug:full" if why == "full" else "debug:denied")
            return self._turn_away(*DEBUG_ANSWERS[why], length)
        part, fault = None, None
        try:
            os.makedirs(self.store.debug_folder, mode=0o700, exist_ok=True)
            handle, part = tempfile.mkstemp(dir=self.store.debug_folder, prefix="upload-", suffix=".part")
            digest = hashlib.sha256()
            with os.fdopen(handle, "wb") as out:
                whole = self._body(length, out, digest)
            if not whole:
                # broken off on its way: nobody is there to be answered
                self.store.tally(now, "debug:rejected", "debug:rejected:broken")
                self.close_connection = True
                return None
            check_zip(part)
            why = self.store.debug_keep(number, part, length, digest.hexdigest(), now)
            if not why:
                part = None
        except Invalid as e:
            fault = e
        except OSError as e:      # the volume is full, or not to be written
            sys.stderr.write("debug: %s\n" % e)
            why = "full"
        finally:
            if part:
                try:
                    os.remove(part)
                except OSError:
                    pass
        if fault:
            self.store.tally(now, "debug:rejected", "debug:rejected:" + fault.code)
            return self._fail(400, str(fault))
        if why:      # the room went, or another zip came in for it, while this one was on its way
            self.store.tally(now, "debug:full" if why == "full" else "debug:denied")
            return self._fail(*DEBUG_ANSWERS[why])
        self.store.tally(now, "debug:accepted")
        return self._send(201, {"ok": True, "stored": True})

    def _crew_send(self, code, payload):
        """An answer of the crews' routes: JSON with what is not ASCII as
        UTF-8, as Bedrock sends its own"""
        return self._send(code, json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8"))

    def _refuse(self, code, why, words):
        """A refusal of the crews' routes: the words for a log, and the code
        Bedrock goes by"""
        return self._crew_send(code, {"ok": False, "error": words, "code": why})

    def _crew_post(self, now, crew):
        """POST /v1/crews, and /v1/crews/<id>/alive, extend, remove, report
        and drop (README.md, Crews): a body of JSON, {} but for a new crew"""
        what = crew.group(2) if crew else None
        if what == "drop" and self.headers.get("X-Real-IP"):
            # the operator's, like /v1/stats: through nginx it is not there
            return self._fail(404, "not found")
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            return self._refuse(411, "length", "length required")
        if length < 0 or length > MAX_CREW_BODY:
            return self._refuse(413, "size", "too large")
        if self.headers.get("Content-Type", "").split(";")[0].strip().lower() != "application/json":
            return self._refuse(415, "type", "send application/json")
        raw = self.rfile.read(length)
        address = self.headers.get("X-Real-IP") or self.client_address[0]
        if what is None:
            return self._crew_new(now, address, raw)
        number = crew.group(1)
        if not CREW_ID.fullmatch(number):
            return self._refuse(404, "gone", "no such live crew")
        if what == "drop":
            if not self.store.drop_crew(number, now):
                return self._refuse(404, "gone", "no such crew, or it ended")
            self.store.tally(now, "crews:dropped")
            return self._crew_send(200, {"ok": True})
        if what == "report":
            return self._crew_report(now, address, number)
        token = (self.headers.get("X-Bedrock-Crew") or "").strip().lower()
        found = {}
        why, ends = self.store.crew_by_owner(number, token if CREW_TOKEN.fullmatch(token) else None, now, what,
                                             found)
        if why == "gone":
            return self._refuse(404, "gone", "no such live crew")
        if why == "token":
            return self._refuse(403, "token", "no token, or not this crew's")
        if what == "remove":
            if not found.get("test"):       # a test crew stays out of the day counts
                self.store.tally(now, "crews:removed")
            return self._crew_send(200, {"ok": True})
        return self._crew_send(200, {"ok": True, "ends": ends})

    def _crew_new(self, now, address, raw):
        """A crew from Bedrock's Community page (POST /v1/crews). It is typed
        by a person and no reading: one that does not fit is turned down and
        counts against nobody (misfits), and only one that is kept counts
        against the limits. One crew is live per sender - its install, else
        its address: a new one ends the one before. With X-Bedrock-Test: 1 it
        is a test crew: listed to test requests alone, posted to the test
        channel, and out of the day counts."""
        try:
            crew = validate_crew(json.loads(raw.decode("utf-8")))
        except Invalid as e:
            self.store.tally(now, "crews:rejected", "crews:rejected:" + e.code)
            return self._refuse(400, e.code, str(e))
        except (ValueError, RecursionError):   # not UTF-8, not JSON, nested too deep, a number too long to read
            self.store.tally(now, "crews:rejected", "crews:rejected:json")
            return self._refuse(400, "json", "not JSON")
        test = self._test()
        made = self.store.add_crew(crew, now, self.store.tokens(self._who(address), now),
                                   lambda: self.crew_limiter.allow(address, now), test)
        if made is None:
            self.store.tally(now, "crews:limited")
            return self._refuse(429, "limited", "too many crews, try again later")
        self.store.tally_many(now, [("crews:posted", 0 if test else 1), ("crews:removed", made["replaced"])])
        return self._crew_send(201, {"ok": True, "id": made["id"], "token": made["token"], "ends": made["ends"]})

    def _crew_report(self, now, address, number):
        """A player reports a crew (POST /v1/crews/<id>/report): counted once
        per sender - its install, else its address - and CREW_REPORTS_HIDE
        from different senders hide it"""
        found = {}
        what = self.store.report_crew(number, now, self.store.tokens(self._who(address), now),
                                      lambda: self.crew_report_limiter.allow(address, now), found)
        if what == "gone":
            return self._refuse(404, "gone", "no such live crew")
        if what == "own":
            return self._refuse(409, "own", "the sender's own crew")
        if what == "limited":
            self.store.tally(now, "crews:limited")
            return self._refuse(429, "limited", "too many reports, try again later")
        if what != "again" and not found.get("test"):
            self.store.tally(now, *(["crews:reported"] + (["crews:hidden"] if what == "hidden" else [])))
        return self._crew_send(200, {"ok": True})

    # -- the Discord link and rep (CONTRACT_link.md)

    def _test(self):
        """Whether the request is a test one (X-Bedrock-Test: 1, as builds
        with Bedrock's dev tools send): it changes the crews alone"""
        return (self.headers.get("X-Bedrock-Test") or "").strip() == "1"

    def _bot(self):
        """Whether the request carries the bot's secret (X-Bedrock-Bot) and
        the service has one (LINK_SECRET_FILE); compared in constant time"""
        secret, given = link_secret(), self.headers.get("X-Bedrock-Bot")
        return bool(secret and given) and hmac.compare_digest(given.strip().encode("utf-8", "replace"),
                                                              secret.encode("ascii"))

    def _json_body(self, most):
        """A body of JSON for the link's routes: (the JSON - None where it is
        no JSON -, False), or (None, True) where the refusal went out already:
        411, 413 over `most` bytes, 415"""
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            self._refuse(411, "length", "length required")
            return None, True
        if length < 0 or length > most:
            self._refuse(413, "size", "too large")
            return None, True
        if self.headers.get("Content-Type", "").split(";")[0].strip().lower() != "application/json":
            self._refuse(415, "type", "send application/json")
            return None, True
        raw = self.rfile.read(length)
        try:
            return json.loads(raw.decode("utf-8")), False
        except (ValueError, RecursionError):   # not UTF-8, not JSON, nested too deep, a number too long to read
            return None, False

    def _link_post(self, now):
        """POST /v1/link: Bedrock sends the code from /link in Bedrock's
        Discord and the handle it read off Game.log. Every POST from an
        address counts against LINK_TRIES_PER_HOUR before the code is looked
        at, so guessing stays slow."""
        address = self.headers.get("X-Real-IP") or self.client_address[0]
        body, refused = self._json_body(MAX_LINK_BODY)
        if refused:
            return None
        if not self.link_limiter.allow(address, now):
            self.store.tally(now, "link:limited")
            return self._refuse(429, "limited", "too many tries, try again later")
        try:
            code, handle = validate_link(body)      # a body that is no JSON comes as None: code json
        except Invalid as e:
            self.store.tally(now, "link:rejected:" + e.code)
            return self._refuse(400, e.code, str(e))
        how, state = self.store.link(code, handle, now)
        if how == "code":
            self.store.tally(now, "link:code")
            return self._refuse(404, "code", "no such live code")
        if how == "taken":
            self.store.tally(now, "link:taken")
            return self._refuse(409, "taken", "the handle is linked to another Discord account")
        self.store.tally(now, "link:" + how)
        return self._crew_send(200, {"ok": True, "handle": state["handle"], "discord": state["discord"],
                                     "rep": state["rep"]})

    def _link_state(self, handle):
        """GET /v1/link/<handle>: whether the handle is linked, and where it
        is, to whom, since when and its rep with the newest reasons"""
        if not CREW_HANDLE.fullmatch(handle):
            return self._refuse(400, "handle", "handle is 3 to 60 characters of A-Z, a-z, 0-9, _ and -")
        state = self.store.link_state(handle)
        if state is None:
            return self._crew_send(200, {"ok": True, "linked": False})
        return self._crew_send(200, dict({"ok": True, "linked": True}, **state))

    def _link_bot(self, now, route):
        """POST /v1/link/codes, /unlink and /rep: the bot's, with its secret"""
        body, refused = self._json_body(MAX_LINK_BOT_BODY)
        if refused:
            return None
        try:
            if route == "/v1/link/codes":
                discord_id, name = validate_link_account(body)
                made = self.store.link_code(discord_id, name, now,
                                            lambda: self.link_code_limiter.allow(discord_id, now))
                if made is None:
                    self.store.tally(now, "link:codes-limited")
                    return self._refuse(429, "limited", "too many codes for this account, try again in an hour")
                self.store.tally(now, "link:codes")
                return self._crew_send(201, dict({"ok": True}, **made))
            if route == "/v1/link/unlink":
                by, value = validate_unlink(body)
                ended = self.store.unlink(by, value, now)
                if ended is None:
                    return self._refuse(404, "none", "nothing is linked there")
                self.store.tally(now, "link:unlinked" if by == "discord_id" else "link:freed")
                return self._crew_send(200, dict({"ok": True}, **ended))
            discord_id, plus, minus, recent = validate_link_rep(body)
            return self._crew_send(200, {"ok": True, "kept": self.store.link_rep(discord_id, plus, minus, recent,
                                                                                 now)})
        except Invalid as e:
            return self._refuse(400, e.code, str(e))

    # -- crew voice channels (CONTRACT_voice.md)

    def _voice(self, now, number, what):
        """POST /v1/voice/<crew>/made and gone: the bot's, with its secret"""
        body, refused = self._json_body(MAX_VOICE_BODY)
        if refused:
            return None
        try:
            channel, invite = validate_voice(body, what == "made")
        except Invalid as e:
            return self._refuse(400, e.code, str(e))
        if what == "gone":
            if not CREW_ID.fullmatch(number) or not self.store.voice_gone(number, channel):
                return self._refuse(404, "none", "no such channel known")
            self.store.tally(now, "voice:gone")
            return self._crew_send(200, {"ok": True})
        why = self.store.voice_made(number, channel, invite, now) if CREW_ID.fullmatch(number) else "gone"
        if why == "gone":
            return self._refuse(404, "gone", "no such live crew")
        if why == "made":
            return self._refuse(409, "made", "the crew has a channel already")
        if why == "taken":
            return self._refuse(400, "channel", "the channel is another crew's")
        self.store.tally(now, "voice:made")
        return self._crew_send(200, {"ok": True})


def serve(store, limiter, host="0.0.0.0", port=PORT, misfits=None, rock_limiter=None, rock_count_limiter=None,
          feedback_limiter=None, debug_limiter=None):
    """The service, not started yet: serve_forever() on the result. A thread
    beside it prunes every ten minutes (Store.prune). The rocks have limits
    of their own: batches (ROCK_POSTS_PER_HOUR) and rocks (ROCKS_PER_HOUR).
    So has the feedback: messages an hour and a day (FEEDBACK_PER_HOUR,
    FEEDBACK_PER_DAY), and the zips that come after them a day
    (FEEDBACK_DEBUG_PER_DAY). So have the crews: posts an hour and a day
    (CREW_POSTS_PER_HOUR, CREW_POSTS_PER_DAY), and reports a day
    (CREW_REPORTS_PER_DAY)."""
    handler = type("BoundHandler", (Handler,), {
        "store": store, "limiter": limiter, "misfits": misfits or Misfits(),
        # the crews': posts from one address an hour and a day and from everyone a day, reports a day
        "crew_limiter": FeedbackLimiter(CREW_POSTS_PER_HOUR, CREW_POSTS_PER_DAY, CREW_POSTS_PER_DAY_ALL),
        "crew_report_limiter": FeedbackLimiter(CREW_REPORTS_PER_DAY, CREW_REPORTS_PER_DAY, sys.maxsize),
        # the link's: POSTs of a code from one address an hour, and codes for one Discord account an hour
        "link_limiter": Limiter(LINK_TRIES_PER_HOUR, sys.maxsize),
        "link_code_limiter": Limiter(LINK_CODES_PER_HOUR, sys.maxsize),
        "rock_limiter": rock_limiter or Limiter(ROCK_POSTS_PER_HOUR, ROCK_POSTS_PER_HOUR_ALL),
        "rock_count_limiter": rock_count_limiter or Limiter(ROCKS_PER_HOUR, ROCKS_PER_HOUR_ALL),
        "feedback_limiter": feedback_limiter or FeedbackLimiter(FEEDBACK_PER_HOUR, FEEDBACK_PER_DAY,
                                                                FEEDBACK_PER_DAY_ALL),
        "debug_limiter": debug_limiter or debug_limit()})
    server = ThreadingHTTPServer((host, port), handler)
    server.daemon_threads = True

    def prune():
        while True:
            try:
                store.prune(int(time.time()))
            except sqlite3.Error as e:
                sys.stderr.write("prune: %s\n" % e)
            time.sleep(600)

    threading.Thread(target=prune, daemon=True).start()
    return server


def parse_time(text):
    """UTC seconds from "1791709800" or "2026-10-11T08:30" (taken as UTC)"""
    if text.isdigit():
        return int(text)
    t = datetime.datetime.fromisoformat(text)
    if t.tzinfo is None:
        t = t.replace(tzinfo=datetime.timezone.utc)
    return int(t.timestamp())


def main(argv=None):
    parser = argparse.ArgumentParser(description="Bedrock's refinery observations")
    parser.add_argument("--backup", metavar="FILE", help="write a consistent copy of the database to FILE and exit")
    parser.add_argument("--rocks-export", metavar="FILE", help="write the rocks kept to FILE as CSV and exit")
    parser.add_argument("--feedback-export", metavar="FILE",
                        help="write the feedback kept to FILE as CSV, the newest first, and exit")
    parser.add_argument("--feedback-debug", nargs=2, metavar=("ID", "FILE"),
                        help="copy the debug folder that came with message ID, a zip, to FILE and exit")
    parser.add_argument("--stats", action="store_true", help="what came in over the last 14 days, and exit")
    parser.add_argument("--purge", action="store_true",
                        help="take readings out: those observed from --since to --until (UTC), of --station or "
                             "all, all or --implausible ones; says how many, and takes them out with --yes")
    parser.add_argument("--rejudge", action="store_true",
                        help="judge the implausible readings again by the rules as they stand: says how many "
                             "would pass, and takes them as plausible with --yes")
    parser.add_argument("--since", default="0")
    parser.add_argument("--until", default=None)
    parser.add_argument("--station")
    parser.add_argument("--implausible", action="store_true")
    parser.add_argument("--yes", action="store_true")
    args = parser.parse_args(argv)
    store = Store(DB_PATH)
    if args.backup:
        store.backup(args.backup)
        print("backed up to", args.backup)
        return 0
    if args.rocks_export:
        with open(args.rocks_export, "w", encoding="utf-8", newline="") as f:
            n = store.rocks_csv(f)
        print("%d rock%s written to %s" % (n, "" if n == 1 else "s", args.rocks_export))
        return 0
    if args.feedback_export:
        with open(args.feedback_export, "w", encoding="utf-8", newline="") as f:
            n = store.feedback_csv(f)
        print("%d message%s written to %s" % (n, "" if n == 1 else "s", args.feedback_export))
        return 0
    if args.feedback_debug:
        number, target = args.feedback_debug
        size = store.debug_copy(int(number), target) if number.isdigit() else None
        if size is None:
            print("message %s has no debug folder" % number)
            return 1
        print("%d bytes written to %s" % (size, target))
        return 0
    if args.stats:
        for day, names in sorted(store.counters(utc_day(time.time() - 13 * 86400)).items()):
            print(day, "  ".join("%s %d" % (name, n) for name, n in sorted(names.items())))
        return 0
    if args.rejudge:
        total, passing = store.rejudge(int(time.time()), args.yes)
        print("%d of %d implausible reading%s %s" % (passing, total, "" if total == 1 else "s",
                                                      "taken as plausible" if args.yes and passing
                                                      else "would pass - again with --yes to take them"))
        return 0
    if args.purge:
        since = parse_time(args.since)
        until = parse_time(args.until) if args.until else int(time.time()) + OBSERVED_FUTURE
        found = store.purge(since, until, args.station, args.implausible, args.yes)
        print("%d reading%s %s" % (found, "" if found == 1 else "s", "taken out" if args.yes and found
                                   else "would be taken out - again with --yes to do it"))
        return 0
    server = serve(store, Limiter(POSTS_PER_HOUR, POSTS_PER_HOUR_ALL),
                   rock_limiter=Limiter(ROCK_POSTS_PER_HOUR, ROCK_POSTS_PER_HOUR_ALL),
                   rock_count_limiter=Limiter(ROCKS_PER_HOUR, ROCKS_PER_HOUR_ALL),
                   feedback_limiter=FeedbackLimiter(FEEDBACK_PER_HOUR, FEEDBACK_PER_DAY, FEEDBACK_PER_DAY_ALL),
                   debug_limiter=debug_limit())
    print("bedrock-api: %s on port %d, %d stations known, %s" % (
        DB_PATH, PORT, len(STATIONS), "refining model loaded" if TABLES else "no refining model"), flush=True)
    print("bedrock-api: %s" % ("the bot's link and voice routes are open to its secret" if link_secret()
                               else "no link secret in %s, so the bot's link and voice routes are not there"
                               % LINK_SECRET_FILE), flush=True)
    crew_mirror(store)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
