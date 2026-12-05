# Refinery observations

A small service that collects what Bedrock reads off refinery terminals and
hands it back per station. The game sets a refinery's cost and processing
time by its current workload, and only the terminal shows that workload
("Current capacity 106 %", "Refinery currently has a moderate workload. A
small surcharge will be added."). With readings from many players, Bedrock
can show how busy each refinery is and what it quotes.

Bedrock only sends refinery readings when the player has agreed to it.

## What is kept

For each reading: the station, when the terminal showed it, the capacity in
per cent and the workload level, and, when a work order was being set up,
its quote: method, cost, processing time and each material with its
quantity, quality and yield. The Bedrock version and the game version go
with it.

Nothing about the player is kept: no name, no account and no IP address.
To tell senders apart, each reading gets a token made from the address and
a salt. The salt exists only in the service's memory and changes every
day, so a token cannot be traced back to an address, not even with a copy
of the database. A reading loses its token after 48 hours. The rate limit
holds addresses in memory for an hour, salted and hashed. The log has the
request line and the status code only.

Since 2.6.7, Bedrock also sends a random number it made for its install the
first time (`X-Bedrock-Install`; `stats=0` in its config leaves it out). The
service counts installs by it and holds back an install that sends too many
readings that do not fit (see Limits below). The number is not stored with
a reading or a rock either: it is held in memory, salted and hashed like
the addresses. Readings are still told apart by the address, since a number
is easily made up. Only a feedback message keeps the number (see Feedback
below).

Requests that come through nginx are counted, by the hour (two weeks) and
by the day (180 days): what was asked for, the Bedrock version and platform
from the User-Agent (`Bedrock/2.6.6 (Windows)`), and how many installs asked
for the stations or sent a reading that day. Installs are told apart by
their number, or by the address for older versions, with the same daily
salt, kept in memory for the day; only the counts are stored.

All readings can be downloaded by anyone as CSV (`/v1/refinery/export.csv`),
including whether each was taken as plausible, but never the token.

## Keeping false reports out

Anyone can send anything to an open service, and the client being open
source means it cannot prove a reading came from a real terminal. So
nothing is taken on its word:

1. **Format.** A reading has to look like what a terminal can show: known
   fields, numbers in range, a time within the last three days, a known
   workload level. Anything else is turned down with `400`.
2. **The game's rules.** A reading that does not fit is kept but marked
   implausible, and it is never handed out. The answer is the same as for
   a plausible reading.
   - A workload level is accepted only at its own capacities: light under
     100 %, moderate 100 to 199 %, heavy 200 to 299 % and extreme from
     300 %, with 10 points either side. Light has no floor, and extreme's
     ceiling is twice the top of what other senders saw it at (the 90th
     percentile over 30 days, once 10 readings from 3 senders are in, and
     only while the levels' medians rise in the game's order).
   - A quote cannot yield more than was put in. Where Bedrock's refining
     model has the factors (`tables.json`), the yield has to match the
     model within 15 % (the model matched every work order measured), and
     cost and time have to stay within wide bands around it (0.1 to 20
     times). Those bands leave room for the workload surcharge and whatever
     else moves the cost, which still has to be learned: in October 2026
     terminals asked 0.26 to 9.6 times the model's cost.
3. **Several senders.** A station's current state is its newest reading
   of the last three hours, each sender's newest counting once - hours
   rather than minutes while few players send, as a workload moves slowly.
   It counts as `confirmed` once another sender saw the same (the same
   workload, the capacity within 15 points or 25 %). Where two or more
   senders agree on something else and outnumber the ones that back the
   newest reading, the newest of theirs stands instead.
4. **Limits.** One sender can report a station at most 12 times an hour,
   and an address can send at most 120 readings an hour in total. nginx
   adds its own limit in front. An install that sends five readings in an
   hour that are turned down or do not fit is held back: its reports are
   refused with `429` for ten minutes, and Bedrock waits that long before
   it sends again. This goes by its number and by its address, so a
   made-up number does not get around it.
5. **Cleaning up.** `--stats` shows what came in each day: readings
   accepted, duplicate, implausible, limited, held and rejected. `--purge` finds
   readings by time, station and plausibility, and removes them only when
   run again with `--yes`. `--rejudge` judges the implausible readings
   again by the rules as they stand, after one was found too strict, and
   takes those that pass as plausible with `--yes`.

## Rock scans

Bedrock also sends the rocks the player scanned, unless sharing is turned
off in Bedrock's Settings. They are kept to work out rock sizes, densities
and the game's formulas for resistance and instability.

For each rock: when it was scanned, the ore, mass, volume in SCU,
resistance and instability as the scan panel printed them, whether the
resistance was printed in colour (a laser on the rock had changed it), the
distance to the rock, the ship and the place, and the composition: each ore
with its share and quality, and the inert share. The Bedrock version and
the game's version and channel go with it, and a random number Bedrock
makes fresh at each start, so that one session's rocks can be looked at
together, such as a rock and the pieces it broke into. That number tells
neither installs nor players apart.

Nothing about the player is kept: no name, no account, no IP address and
no install number. Like a refinery reading, each rock gets a token to tell
senders apart and loses it after 48 hours. Each rock also keeps which of its
sender's rocks of that day (UTC) it was, 1 for the first, so that the
analysis can count no sender for more than so many rocks a day: one who
sends thousands weighs no more than a player who mined all day. The number
says nothing of who sent it. The rocks themselves are kept.

A batch that does not fit the format is turned down whole with `400`, and
counts towards holding an install back, as for refinery readings. A rock
whose figures do not fit together is kept but marked, and left out of the
analysis: bigger than the largest rock (59.22 SCU), lighter than its volume
at density 1 or heavier than the densest element its ore can hold (with
room for the panel's rounding), the panel's first figures before the game
knows what the rock is made of (density 1, no resistance, no instability;
ice aside), a composition that does not add up to 100 %, or a quality its
ore never comes out at (each ore has eight). The answer does not say which,
and such rocks do not hold the sender back, as a panel is easily misread.

An address can send 60 batches and 300 rocks an hour, and everyone together
20000 batches and 100000 rocks; more is turned down with `429`. A player
mining hard scans about 100 rocks an hour.

The rocks are not handed out: only the operator can download them, from
inside the containers' network (`/v1/rocks/export.csv`) or with
`python app.py --rocks-export FILE`.

## Feedback

Bedrock's Feedback page lets a player write to the developer. A message is
sent when the player clicks Send.

For each message: when it came in, the text, the name if the player gave
one, the install number if Bedrock sent one (`X-Bedrock-Install`), the
Bedrock version, the game's version and channel, and Windows or Linux. This
is the only place where a name or the install number is stored.

No account and no IP address is kept. Like a refinery reading, each message
gets a token to tell senders apart and loses it after 48 hours.

A message that does not fit the format is turned down with `400`. It is
typed by a person and is no reading: it does not count towards holding an
install back, and an install that is held back for its readings can still
send a message. The same text from the same sender within 24 hours is kept
once; the sender is the install by its number, or the address where
Bedrock sent none.

An address can send 5 messages an hour and 20 a day, and everyone together
500 a day; more is turned down with `429` and not kept. Only a message that
is kept counts: not one that was turned down, and not one that was kept
already.

A bug report can bring the player's debug folder with it: Bedrock zips the
folder and sends the zip after the message. The zip is kept as a file
beside the database (`feedback/<id>.zip` in the data volume), with its size
and its sha256 in the message's row, and it is deleted after 90 days; the
message stays. Nothing in a zip is unpacked on the server. It is checked by
its directory alone: at most 300 files, no file name that leads out of the
folder (an absolute path, a drive letter or `..`), and at most 1 GiB
unpacked by its own count. A zip is at most 32 MiB, an address can send 3 a
day, and all the zips kept take at most 2 GiB. A zip that may not come does
not cost the message: the message is kept, and the answer says that the zip
is refused.

The messages are not handed out: only the operator can read them, from
inside the containers' network (`/v1/feedback/export.csv`, and the newest
100 in `/v1/stats`) or with `python app.py --feedback-export FILE`. A zip
only goes to the operator as well, from inside the containers' network
(`/v1/feedback/<id>/debug.zip`) or with `python app.py --feedback-debug ID
FILE`.

## Crews

Bedrock's Community page lets a player look for crew. A crew is a short
note: the in-game handle, the Discord user name, a line of text, the ship,
the place, the PC's time zone and the game's channel. Every Bedrock lists
the crews that are live, newest first.

A crew is live as long as its Bedrock runs, however long ago it was posted.
While the crew is listed, its Bedrock tells the service every 5 minutes
that it still runs; after 15 minutes without that, the crew ends. Each
answer says when that would be: `ends`, the last sign of life and 15
minutes. The player can remove the crew, and Bedrock removes it when it
closes. (Until 5 December 2026 a crew lived 3 hours and could be extended
up to 12; the rows from then go by their sign of life alone as well.)

Each sender has one live crew: a new one ends the one before. The sender is
the install, by its number (`X-Bedrock-Install`), or the address where
Bedrock sent none.

The text is one line of up to 140 characters. It may not hold a link -
`http://`, `www.`, a Discord invite or a word like a domain, such as
`example.com` - or a word of the operator's list: the file
`BEDROCK_CREW_WORDS` (`/data/crew_words.txt` if not set), one word or phrase
a line, whole words, case aside; lines that begin with `#` are left aside.
The service reads the file again when it changes. Without the file there is
no list.

Players can report a crew. Reports from 3 different senders hide it: it is
no longer listed. Nobody can report their own crew.

An address can post 6 crews an hour and 20 a day, and everyone together
1000 a day, and no crew is taken while 300 are live; an address can send 20
reports a day. More is turned down with `429`. A crew that does not fit the
format is turned down with `400`; it is typed by a person, so it does not
count towards any limit or towards holding an install back.

For each crew the service keeps what is listed, when it last gave a sign of
life, Bedrock's version, and the sha256 of its token, never the token. No
account, IP address or install number is kept. To find the sender's live
crew again, the crew keeps the sender's token of the day (the install number
or the address with the daily salt, as for readings); it goes when the crew
ends. A report keeps the reporter's token the same way, and goes with the
crew. A crew is deleted 10 minutes after it ended and its post in Discord is
gone; a hidden crew is kept 48 hours for the operator, then deleted. No crew
is kept longer than 48 hours after it ended or was hidden. What came of the
crews is counted by day, without names.

The operator sees the hidden crews in `/v1/stats` and can end any crew,
hidden or not (`POST /v1/crews/<id>/drop`), from inside the containers'
network only.

A crew posted with the header `X-Bedrock-Test: 1` (Bedrock's builds with
its dev tools send it) is a test crew: it is listed only to requests that
send the header too - they get every crew, the test ones marked
`"test": true` - and posted to the test channel instead of #crew-finder,
without the role ping (below). Limits, one crew per sender, alive, extend,
remove and reports are as for any crew; test crews stay out of the day
counts.

A crew whose handle is linked to a Discord account (Discord link and rep,
below) is listed with `"linked": true`, the linked account's name as
`discord` and the handle's rep; its post in Discord names the account.

A crew has a name: 3 to 32 characters on one line, checked as the text is
(no link, no word of the operator's list). It is the title of the crew's
post in Discord and the name of its voice channel (Crew voice channels,
below). A crew sent without one - older builds - has `""`.

### Discord's #crew-finder

Where the service has a bot's token and a channel, it posts each live crew
to that channel as well, and deletes the post once the crew ends, is
removed, replaced, hidden or dropped. It is set up by:

- `BEDROCK_DISCORD_TOKEN_FILE`: the file with the bot's token, the token
  alone in it, readable by the service alone (mode 600);
  `/data/discord_bot_token` if not set
- `BEDROCK_CREW_CHANNEL`: the id of the #crew-finder channel
- `BEDROCK_CREW_PING_ROLE`: the id of the role a new crew pings ("Crew
  ping"); none where it is empty
- `BEDROCK_CREW_TEST_CHANNEL`: the id of the channel the test crews go to,
  pinging nobody; where it is empty, no test crew is posted. With it and
  without `BEDROCK_CREW_CHANNEL`, the test crews alone are posted.

Without the token or the channel there is no mirror, and the crews work in
Bedrock alone; the service says which at start-up. The bot needs to see the
channel, send messages and embed links in it, and to mention the role
(Discord's "Mention @everyone, @here and All Roles", or a role anyone may
mention). Its own posts it deletes without more.

A post is one embed: the handle as its title ("Ravaxx is looking for
crew") - or, for a crew with a name, the name as the title and "Ravaxx is
looking for crew" above it as the author -, the text, and the ship, the
place, the time zone (`UTC+1`), the game's channel where it is not LIVE, and
the Discord user name. What the
player typed is escaped for Discord's markdown, so it shows as typed and
pings nobody (the author line shows no markdown: the handle goes there as
it is); the post pings the role alone. The crew's id goes along as an
enforced nonce, so a post sent again after its answer was lost is made once.
The post of a linked handle names the account by a mention with a check
(`<@id> ✓`; a mention in an embed pings nobody) and, after the game's
channel or the time zone, the handle's rep (`+12 −1`) where it has any - as
it stands when the post is made; the post is not edited later, but for its
voice channel: once the bot made it, the post gets the field "Voice" with
the channel (`<#id>`) after "Discord", and nothing else changes. A test
crew's footer reads "From Bedrock · test".

A thread of its own does this, one request at a time, so no answer to
Bedrock waits for Discord. It goes by what the database holds: whatever
was left undone when the service stopped is done when it starts again.
Where Discord answers 429 it waits the `retry_after` given; any other
failure, an error status or no answer, waits 1, 2, 4 ... 300 seconds as
they come in a row. A post that fails for a day, or its deletion, is given
up and logged. A deletion answered 404 is done. The edit that names the
voice channel waits and backs off the same way; answered 404 - the post is
gone - it is done, and a post that is gone is left alone. The token goes to
Discord alone, never into a log line or an answer.

## Discord link and rep

A player links their Discord account to their in-game handle: `/link` in
Bedrock's Discord has the bot ask the service for a code that only the
player sees; the player enters it on Bedrock's Community page, and Bedrock
sends it with the handle it read off the game's log (`POST /v1/link`). A
crew of a linked handle then shows a check and the handle's rep, in Bedrock
and in #crew-finder. Rep is given in Discord alone (the bot's `/rep`); the
bot pushes each account's counts and newest votes here. The rep of a handle
sums the rep of every Discord account ever linked to it, so a new account
does not start anew.

One handle has one linked account at most, and one account one handle:
linking an account that holds another handle moves it, and a handle held
by another account is refused (`taken`) until that account unlinks
(`/unlink`) or a moderator frees it. Handles are compared without case.

A code is 6 characters of `ABCDEFGHJKMNPQRSTUVWXYZ23456789`, holds 10
minutes and is used once; a new code for the same account ends the one
before. An account gets 6 codes an hour, and an address may send 10 codes
an hour to `POST /v1/link` - counted before the code is looked at, so
guessing stays slow.

What is kept, and how long:

- a code: only its sha256, with the account's Discord id and user name and
  when it stops holding; it goes when it is used, replaced or over
- every link made (a history): the handle (lowercase, and as Bedrock sent
  it), the Discord id and user name, from when and until when it held; kept
  as long as the rep is, so a handle keeps the rep of its accounts
- each account's rep as the bot pushed it last: the counts and its newest 5
  votes (+1 or −1, the reason, the giver's display name and when), kept for
  an account linked now or before, or one that holds a live code; the rep of
  an account whose code went unused goes with the code

No address or install number is kept with any of it, and the log line names
no handle a link is asked for (`/v1/link/<handle>`).

The bot's routes need the secret both containers share, sent as the header
`X-Bedrock-Bot`: the content of the file `BEDROCK_LINK_SECRET_FILE`
(`/data/link_secret` if not set), 64 lowercase hex characters, white space
around them aside, readable by the service alone (mode 600). It is compared
in constant time and never goes into a log line or an answer. Without the
right secret - or without the file - a bot route answers as a route that
does not exist. The service says at start-up whether it has the secret, and
reads the file again when it changes.

## Crew voice channels

Players join a crew's voice channel in Bedrock's Discord straight from
Bedrock. The bot makes the channel for each live crew that has a name and
whose handle is linked - also when the link comes after the post - named as
the crew, with an invite; the service lists the invite with the crew, and
the crew's post names the channel. The account linked to the handle when the
channel is made owns it: it may keep members out of it (the bot's "Kick from
crew"). The bot asks the service what to make and what to end every 10
seconds (`GET /v1/voice/jobs`); a channel goes once its crew is no longer
live (ended, removed, replaced, hidden or dropped) and nobody is in it, so a
crew that ends does not throw anyone out of their talk.

At most 40 channels of crews, and 10 of test crews, are there at a time; a
crew beyond that gets none until a place frees up while it lives. Test
crews' channels go to the bot's test category.

What is kept, and how long: for each channel the crew's id, the channel's
Discord id, the invite's code, the owner's Discord id, whether it is a test
crew's, when it was made and whether the crew's post was edited for it -
until the bot says the channel is gone. The voice routes are the bot's, with
the secret of the link (`X-Bedrock-Bot`); the poll's answers stay out of the
log.

## API

All paths start with `/bedrock/api`. Answers are JSON unless noted.

### `POST /v1/refinery/observations`

One reading, `Content-Type: application/json`, at most 16 KB:

```json
{
  "v": 1,
  "bedrock": "2.6.7",
  "game": "4.10.2",
  "channel": "LIVE",
  "observed": 1791709800,
  "station": "Checkmate",
  "capacity": 106,
  "workload": "moderate",
  "quote": {
    "method": "DINYX_SOLVENTATION",
    "cost": 4210,
    "seconds": 23040,
    "items": [
      {"material": "Iron (Ore)", "quantity": 1050, "quality": 874, "yield": 958}
    ]
  }
}
```

- `observed` is UTC seconds. Readings up to three days old are accepted, so
  Bedrock can send them after being offline.
- `station` is spelled as in `stations.txt`. A station that is not listed
  there is stored, but it is not shown until it is added.
- `workload` is one of `light`, `moderate`, `heavy` or `extreme`.
- Quantities and yields are in cSCU, cost in aUEC, and `method` is the
  game's key for the method.
- `capacity`, `workload` and `quote` are each optional, but a reading needs
  at least one of them.

The answer is `201 {"ok": true, "stored": true}`, or `200` with
`"stored": false` when the same reading was already stored. Errors: `400`
for a reading that does not fit the format, `413` when it is too large,
`415` when the content type is not JSON, and `429` when a limit is reached
or the install is held back.

### `GET /v1/refinery/stations`

Each station's current state. It is `fresh` when made from readings of the
last three hours. Otherwise it is the newest plausible reading of the last
seven days, with `sources` 0. Where that reading has the capacity but not
the workload, `workload` is the level the capacity gives and
`workload_read` is `false`.

```json
{"generated": 1791710100, "days": 7, "window": 10800, "stations": [
  {"station": "Checkmate", "capacity": 106, "workload": "moderate",
   "workload_read": true, "observed": 1791709800, "fresh": true,
   "sources": 2, "confirmed": true, "seen_24h": 5, "quotes_24h": 2}
]}
```

### `GET /v1/refinery/quotes?days=14&station=Checkmate`

Plausible quotes from the last `days` days (1 to 60, 14 when not given),
newest first, optionally for one station, at most 5000.

### `GET /v1/refinery/export.csv`

Every reading stored, as CSV, with `plausible` and `reason`.

### `POST /v1/rocks/observations`

The rocks scanned, 1 to 50 in a batch, `Content-Type: application/json`, at
most 64 KB:

```json
{
  "v": 1,
  "bedrock": "3.0.3",
  "game": "4.10.2",
  "channel": "LIVE",
  "session": "9f3a1c2b7d4e6f80",
  "rocks": [
    {"observed": 1793000000, "ore": "Taranite", "mass": 25005, "scu": 32.38,
     "resistance": 36, "printed": "white", "instability": 302.71,
     "range": 27, "ship": "prospector", "place": "Pyro - Pyro II",
     "parts": [{"ore": "Taranite", "percent": 9.37, "quality": 957},
               {"ore": "Taranite", "percent": 38.51, "quality": 310},
               {"inert": true, "percent": 52.11}]}
  ]
}
```

- `session` is 16 lowercase hex characters, made fresh at each start of
  Bedrock.
- `observed` is UTC seconds. Rocks up to three days old are accepted.
- `ore` is one of Agricium, Aluminium, Aslarite, Beryl, Bexalite, Borase,
  Copper, Corundum, Gold, Hephaestanite, Ice, Iron, Laranite, Lindinium,
  Ouratite, Quantainium, Quartz, Riccite, Savrilium, Silicon, Stileron,
  Taranite, Tin, Titanium, Torite or Tungsten.
- `mass` is in kg, `scu` from 0.01 to 100, `resistance` in per cent as
  printed and `instability` as printed; either is `-1` when it was not read.
- `printed` is `white`, or `colour` when the panel printed the resistance
  green or red because a laser on the rock had changed it.
- `range` is the distance in metres (`0` when not known), `ship` is
  `prospector`, `mole`, `golem` or `hyun`, and `place` takes the
  characters of a station's name, up to 64.
- `parts` is the composition in the panel's order, up to 8 lines: an ore
  with its share in per cent and its quality (0 to 1000), or the inert
  share. It is empty when the list was not read whole.
- `game`, `channel`, `printed`, `range`, `ship`, `place` and `parts` are
  optional.

The answer is `201 {"ok": true, "stored": 2, "duplicates": 0}`, or `200`
with `"stored": 0` when every rock was already stored. Errors as for a
refinery reading; a `400` turns down the whole batch.

### `GET /v1/rocks/export.csv`

For the operator, from inside the containers' network only, like
`/v1/stats`. Every rock stored, as CSV, with why it was marked
(`implausible`) and which of its sender's rocks of the day it was
(`sender_nth`), but never the token. The same as
`python app.py --rocks-export FILE`.

### `POST /v1/feedback`

A message from Bedrock's Feedback page, `Content-Type: application/json`, at
most 16 KB. The install number comes in the `X-Bedrock-Install` header,
where Bedrock sends one:

```json
{
  "text": "The rock panel shows no list since 4.10.3.\nMOLE, pilot seat.",
  "name": "Rockhound",
  "version": "3.0.4",
  "game": 41003,
  "channel": "LIVE",
  "os": "windows"
}
```

- `text` is 1 to 4000 characters after trimming. Line breaks are kept, as
  `\n` however they were written (a Windows text field writes `\r\n`), and
  a tab becomes a space. Any other control character is a format error.
- `name` is up to 40 characters on one line after trimming. It is left out
  or empty when the player gave none.
- `version` is Bedrock's version, `game` the game's as a whole number
  (`41003` for 4.10.3, `0` when not known), `channel` up to 20 characters on
  one line, and `os` is `windows` or `linux`.
- `name`, `game`, `channel` and `os` are optional. Keys the service does not
  know are ignored.
- `debug`, in a bug report, is the size in bytes of the zip Bedrock sends
  after the message: the player's debug folder. It is left out, or `0`, when
  there is none.

The answer is `201 {"ok": true, "stored": true}`, or `200` with
`"stored": false` when the same sender sent the same text in the last 24
hours. Errors: `400` for a message that does not fit the format, `413` when
it is too large, `415` when the content type is not JSON, and `429` when a
limit is reached.

With `debug`, the answer also says where the zip goes and what lets it in:
`{"ok": true, "stored": true, "id": 12, "upload": "0123...cdef"}` - the
message's number and a token of 32 hex characters, good for one upload
within 60 minutes. A message that was kept already (`200`) gets a new token
as long as it has no zip, so an upload that failed can be tried again; the
token before stops holding. When the zip may not come, the answer has
`"debug": "refused"` instead of `id` and `upload`: the zip is larger than 32
MiB, the address has been given its 3 tokens of the day, or the zips kept
leave no room. When the message has its zip already, it has
`"debug": "stored"`. The message is kept either way.

### `POST /v1/feedback/<id>/debug`

The zip of a bug report's debug folder, sent to its message's number:
`Content-Type: application/zip`, at most 32 MiB, and the token from the
message's answer in the `X-Bedrock-Upload` header. The answer is
`201 {"ok": true, "stored": true}`. Errors:

- `400` when it is not a zip, or has files that are not allowed (see
  Feedback above)
- `403` when the token is wrong, was used or is older than 60 minutes
- `404` when there is no such message
- `409` when the message has its zip already
- `411` without a `Content-Length`, `413` when that is more than 32 MiB -
  nothing of the zip is read then - and `415` when the content type is not
  `application/zip`
- `507` when the zips kept leave no room for it

A token lets one zip try: it is used up once the service starts to take the
zip, whether the zip is then kept or turned down. The other errors leave it
as it is. An upload never counts towards holding an install back.

### `GET /v1/feedback/export.csv`

For the operator, from inside the containers' network only, like
`/v1/stats`. Every message stored, newest first, as CSV: `id`, `received`,
`install`, `name`, `text`, `version`, `game`, `channel`, `os` and
`debug_size` (the bytes of its zip, empty when it has none), but never a
token. The same as `python app.py --feedback-export FILE`. The file is
UTF-8, and `name` and `text` are whatever was typed: a spreadsheet takes a
cell that begins with `=`, `+`, `-` or `@` as a formula, so import them as
text.

### `GET /v1/feedback/<id>/debug.zip`

For the operator, from inside the containers' network only, like the
export: the zip that came with message `<id>`, as it was kept
(`application/zip`, `Content-Disposition: attachment`). 404 "no debug
folder" where the message has none or there is no such message, 404 "not
found" through nginx. The same as `python app.py --feedback-debug ID FILE`.

### `GET /v1/crews`

The live crews, newest first, at most 100:

```json
{"ok": true, "generated": 1796100060, "crews": [
  {"id": "3f9c0a7d21b84e65", "handle": "Ravaxx", "discord": ".ravaxx",
   "text": "MOLE run in the Keeger Belt, need 2 turret operators.",
   "ship": "Argo MOLE", "place": "Nyx - Keeger Belt", "tz": 60,
   "channel": "LIVE", "posted": 1796100000, "ends": 1796110800,
   "linked": false, "name": "Keeger Belt run", "voice": ""}
]}
```

`tz` is the time zone in minutes east of UTC, and `posted` and `ends` are
UTC seconds. What is not ASCII comes as UTF-8, in the answers of every crew
route. Bedrock asks when its Community page opens, and every 60 seconds
while the Crews tab shows.

Each crew has `"linked": true` or `false`. A linked crew's `discord` is the
linked account's user name, not the one typed, and it has `"rep": {"plus":
12, "minus": 1}`, the handle's sum. Test crews are listed only with the
header `X-Bedrock-Test: 1`, each with `"test": true`. Each crew has its
`name` (`""` where it has none) and `voice`: `"https://discord.gg/<code>"`,
the invite to its voice channel, once the bot made one, else `""`.

### `POST /v1/crews`

A crew, `Content-Type: application/json`, at most 4 KB, with the install
number in the `X-Bedrock-Install` header where Bedrock sends one:

```json
{
  "handle": "Ravaxx",
  "discord": ".ravaxx",
  "text": "MOLE run in the Keeger Belt, need 2 turret operators.",
  "ship": "Argo MOLE",
  "place": "Nyx - Keeger Belt",
  "tz": 60,
  "channel": "LIVE",
  "version": "3.1.0",
  "name": "Keeger Belt run"
}
```

- `handle` is 3 to 60 characters of `A-Z`, `a-z`, `0-9`, `_` and `-`, as
  the game's log names the player.
- `discord` is the Discord user name, 2 to 32 characters of `a-z`, `0-9`,
  `_` and `.` without `..`. It is lowercased before it is checked.
- `text` is 1 to 140 characters after trimming, on one line: any control
  character in it is a format error. No links, and no word of the
  operator's list (see Crews above).
- `ship` is up to 40 characters and `place` up to 60, each on one line, and
  `""` when not known.
- `tz` is whole minutes east of UTC, -720 to 840 (UTC+1 is 60).
- `channel` is `""` or 1 to 20 characters of `A-Z` and `-`.
- `version` is Bedrock's version.
- `name` is 3 to 32 characters after trimming, on one line, checked as the
  text is (code `name`, or `link` and `words`); it may be left out or `""`.
- Keys the service does not know are ignored.

The answer is `201 {"ok": true, "id": "3f9c0a7d21b84e65", "token":
"0123...cdef", "ends": 1796100900}`: `ends` is 15 minutes on, unless a sign
of life comes. The token, 32 hex characters, is the crew's key for the
routes below; Bedrock keeps it in memory only.

Every refusal on the crew routes is `{"ok": false, "error": "...", "code":
"..."}`. Bedrock goes by the status and the code, never by `error`:

- `400` with the code of the field that does not fit: `json`, `handle`,
  `discord`, `name`, `text`, `link`, `words`, `ship`, `place`, `tz`,
  `channel` or `version`
- `411` (`length`) without a `Content-Length`, `413` (`size`) when it is
  over 4 KB, and `415` (`type`) when the content type is not JSON
- `429` (`limited`) when a limit is reached

With the header `X-Bedrock-Test: 1` the crew is a test crew (see Crews).

### `POST /v1/crews/<id>/alive`, `/extend` and `/remove`

From the crew's own Bedrock, with the crew's token in the `X-Bedrock-Crew`
header and the body `{}`:

- `alive`, every 5 minutes while the crew is listed and Bedrock runs:
  `200 {"ok": true, "ends": 1796101800}` - its sign of life and 15 minutes
- `extend`, which only older test builds send: a sign of life, as `alive`,
  with the same answers; never `409`
- `remove`: the crew ends now, `200 {"ok": true}`

Each answers `403` (`token`) without the crew's token, and `404` (`gone`)
when there is no such live crew: it ended, was removed or was hidden.

### `POST /v1/crews/<id>/report`

Body `{}`. `200 {"ok": true}`, also when the sender reported the crew
before: each sender counts once. `409` (`own`) for the sender's own crew,
`404` (`gone`) when there is no such live crew, and `429` (`limited`).

### `POST /v1/crews/<id>/drop`

For the operator, from inside the containers' network only, like
`/v1/stats`; through nginx it is not there (404 "not found"). Body `{}`:
ends a crew, hidden or not. `200 {"ok": true}`, or `404` (`gone`) when there
is no such crew or it ended already.

### `POST /v1/link`

From Bedrock's Community page, with `X-Bedrock-Install` where Bedrock sends
it, `Content-Type: application/json`, at most 4 KB: `{"code": "K7QM4P",
"handle": "Ravaxx", "version": "5.0.0"}` - the code from `/link`, uppercase
without white space or `-`, and the handle Bedrock read off the game's log.

- `200 {"ok": true, "handle": "Ravaxx", "discord": "ravaxx", "rep":
  {"plus": 12, "minus": 1}}`: linked now; also when the handle was linked to
  this account already
- `404` (`code`): no such live code - wrong, used or over its 10 minutes
- `409` (`taken`): the handle is linked to another Discord account
- `400` (`json`, `code`, `handle` or `version`)
- `429` (`limited`): more than 10 tries from this address in an hour
- `411`, `413` and `415` as on the crew routes

Every refusal of the link routes is `{"ok": false, "error": "...", "code":
"..."}`, as on the crew routes.

### `GET /v1/link/<handle>`

`200 {"ok": true, "linked": false}`, or for a linked handle `{"ok": true,
"linked": true, "handle": "Ravaxx", "discord": "ravaxx", "since":
1796100000, "rep": {"plus": 12, "minus": 1}, "recent": [{"value": 1,
"reason": "...", "giver": "...", "at": 1796090000}, ...]}` - `recent` the
newest 5 votes over every account the handle had, newest first. `400`
(`handle`) for a handle that is not one.

### The bot's routes

With the header `X-Bedrock-Bot: <secret>` (see Discord link and rep), bodies
as JSON of at most 16 KB:

- `POST /v1/link/codes`, `{"discord_id": "<id>", "discord_name": "<user
  name>"}`: `201 {"ok": true, "code": "K7QM4P", "expires": 1796100600,
  "handle": "<the handle the account holds now, or empty>"}`; `400`
  (`json`, `discord_id` - 1 to 20 digits, no leading 0 - or `discord_name`,
  checked as a crew's `discord`); `429` (`limited`) past 6 codes an hour for
  the account
- `POST /v1/link/unlink`, `{"discord_id": "<id>"}` (a member's own link) or
  `{"handle": "<handle>"}` (a moderator frees a handle): `200 {"ok": true,
  "handle": "Ravaxx", "discord_id": "<id>"}`; `404` (`none`) where nothing is
  linked; `400` (`json` - neither or both -, `discord_id` or `handle`)
- `POST /v1/link/rep`, `{"discord_id": "<id>", "plus": 12, "minus": 1,
  "recent": [{"value": 1, "reason": "<8 to 200 characters, one line>",
  "giver": "<1 to 32 characters>", "at": <unix>}, ...]}` - at most 5 votes,
  newest first: `200 {"ok": true, "kept": true}`, or `"kept": false` for an
  account that was never linked and holds no live code (nothing is stored);
  `400` (`json`, `discord_id`, `plus`, `minus` or `recent`)
- `GET /v1/link/discords`: `200 {"ok": true, "discords": ["<id>", ...]}`,
  every account linked now or before, for the bot's hourly push
- `GET /v1/voice/jobs`: `200 {"ok": true, "make": [{"crew": "<id>", "name":
  "Keeger Belt run", "owner": "<discord id>", "test": false, "ends":
  1796110800}, ...], "end": [{"crew": "<id>", "channel": "<channel id>"},
  ...]}` - `make` the crews that should have a voice channel and have none,
  within the caps, the oldest first; `end` the channels whose crew is no
  longer live
- `POST /v1/voice/<crew>/made`, `{"channel": "<channel id>", "invite":
  "<invite code>"}` (bodies here at most 4 KB): `200 {"ok": true}` - kept,
  also when the same channel comes again; `404` (`gone`) where the crew is
  no longer live; `409` (`made`) where it has another channel; `400`
  (`json`, `channel` - also one that is another crew's - or `invite`, 2 to
  32 of `A-Z`, `a-z`, `0-9` and `-`)
- `POST /v1/voice/<crew>/gone`, `{"channel": "<channel id>"}`: the channel
  is deleted, or was gone already - `200 {"ok": true}`; `404` (`none`)
  where it is not known; `400` (`json` or `channel`)

`411`, `413` and `415` as on the crew routes.

### `GET /v1/health`

The number of readings, of rocks, of feedback messages and of their zips
stored, how many crews are live, and today's counts for the readings:
`{"ok": true, "version": 1, "observations": N, "rocks": N, "feedback": N,
"feedback_debug": N, "crews": N, "today": {"accepted": …, "duplicate": …,
"implausible": …, "limited": …, "held": …, "rejected": …}}`

### `GET /v1/stats?days=90`

For the operator's admin page, from inside the containers' network only: a
request through nginx (it carries `X-Real-IP`) gets a 404. The counters by
day (`req:<route>`, `agent:<version>`, `platform:<os>`, `clients`,
`senders` and the outcomes above, for rocks `rock-senders` and the
same outcomes as `rocks:accepted` and so on, and for feedback
`feedback-senders`, `feedback:accepted`, `feedback:duplicate`,
`feedback:limited` and `feedback:rejected`, and for their zips
`debug:offered`, `debug:refused`, `debug:stored`, `debug:accepted`,
`debug:rejected`, `debug:denied` and `debug:full`), the requests by hour, the
readings and quotes received by day, each station's state and how often it
was read.

And the feedback (`feedback`): the newest 100 messages, newest first
(`messages`, each with `id`, `received`, `install`, `name`, `text`,
`version`, `game`, `channel`, `os` and `debug_size`), how many came in by
day (`came_in`), and how many are stored (`totals`).

And the crews (`crews`): what came of them by day (`days`, the days with
any, oldest first, each with `day`, `posted`, `reported`, `hidden`,
`removed` - by their senders, or replaced by a new post - and `ended` -
their time was up, or no sign of life), how many are `live`, and the
`hidden` ones, newest first, each as `GET /v1/crews` lists a crew and with
its `reports`. The counters have them as `crews:posted` and so on, and
`crews:dropped` (by the operator), `crews:limited`, `crews:rejected` and
`crews:rejected:<code>`.

## Running it

Python 3.12 or newer, nothing else:

    python app.py                      # port 8080, database /data/refinery.db
    python -m unittest test_app        # the tests, on a free port and a temporary database
    python app.py --stats
    python app.py --purge --since 2026-10-11T08:00 --until 2026-10-11T09:00 --station Checkmate
    python app.py --purge --since 2026-10-11T08:00 --implausible --yes
    python app.py --backup FILE        # a consistent copy while the service runs
    python app.py --feedback-export FILE  # the feedback as CSV, newest first
    python app.py --feedback-debug ID FILE  # the zip that came with message ID
    python app.py --rocks-export FILE  # the rock scans as CSV
    python make_tables.py              # tables.json again, after the refining headers change

The environment variables `BEDROCK_API_DB`, `BEDROCK_API_PORT`,
`BEDROCK_API_PREFIX`, `BEDROCK_API_STATIONS`, `BEDROCK_API_TABLES`,
`BEDROCK_API_POSTS_PER_HOUR`, `BEDROCK_API_POSTS_PER_HOUR_ALL`,
`BEDROCK_API_ROCK_POSTS_PER_HOUR`, `BEDROCK_API_ROCK_POSTS_PER_HOUR_ALL`,
`BEDROCK_API_ROCKS_PER_HOUR`, `BEDROCK_API_ROCKS_PER_HOUR_ALL`,
`BEDROCK_API_FEEDBACK_PER_HOUR`, `BEDROCK_API_FEEDBACK_PER_DAY`,
`BEDROCK_API_FEEDBACK_PER_DAY_ALL`, `BEDROCK_API_FEEDBACK_DEBUG_MAX` and
`BEDROCK_API_FEEDBACK_DEBUG_TOTAL` (both in bytes),
`BEDROCK_API_FEEDBACK_DEBUG_PER_DAY`, `BEDROCK_API_FEEDBACK_DEBUG_DAYS`,
`BEDROCK_API_FEEDBACK_UPLOAD_MINUTES`, `BEDROCK_API_CREW_POSTS_PER_HOUR`,
`BEDROCK_API_CREW_POSTS_PER_DAY`, `BEDROCK_API_CREW_POSTS_PER_DAY_ALL`,
`BEDROCK_API_CREW_LIVE_MOST` and `BEDROCK_API_CREW_REPORTS_PER_DAY` change
the defaults, and `BEDROCK_CREW_WORDS` names the operator's list of words a
crew may not hold. `BEDROCK_DISCORD_TOKEN_FILE`, `BEDROCK_CREW_CHANNEL` and
`BEDROCK_CREW_PING_ROLE` set up Discord's #crew-finder (see Crews).

## Deploying it behind nginx with Docker Compose

1. Copy `app.py`, `stations.txt`, `tables.json` and `Dockerfile` into a
   folder next to the compose file, for example `./bedrock-api`.
2. Add the service in `deploy/compose-service.yml` to the compose file,
   along with its volume, and run `docker compose up -d --build bedrock-api`.
3. Add the parts of `deploy/nginx.conf` to the site's configuration. Then
   check it with `nginx -t` and reload.
4. Check it from outside:
   `https://the-forsaken.org/bedrock/api/v1/health`.
5. Add `deploy/backup.sh` to the daily backup.

The Discord parts are set up by the environment lines in
`deploy/compose-service.yml` and two files in the data volume, each
readable by the container's user alone (mode 600): the bot's token
(`/data/discord_bot_token`) and the link secret (`/data/link_secret`, 64
lowercase hex, made once, for example with `python3 -c "import secrets;
print(secrets.token_hex(32))"`). The same secret goes into the bot's data
volume (its `BEDROCK_LINK_SECRET_FILE`); without it on both sides the bot
registers no link commands and the service has no bot routes. The links
and the rep are in the database, so `deploy/backup.sh` takes them.

The container runs as a user without privileges, with a read-only file
system apart from its data volume, and is reached only through nginx on the
stack's network. To look at the data or clean it up on the server, use
`docker exec bedrock-api python app.py --stats` or the same with `--purge`.
To read the feedback, write it into the data volume with
`docker exec bedrock-api python app.py --feedback-export /data/feedback.csv`,
copy it out with `docker cp bedrock-api:/data/feedback.csv .` and delete it
there. A bug report's zip comes out the same way, with
`--feedback-debug ID /data/debug.zip`. The zips are files in the data
volume (`/data/feedback`), not in the database: `deploy/backup.sh` does not
take them.

The zips need a location of their own in nginx, the third part of
`deploy/nginx.conf`: `/bedrock/api/v1/feedback/` with
`client_max_body_size 32m`, where the rest of the API takes 64 KB. It has
`client_body_timeout 120s`, the longest pause an upload may make, and
`proxy_request_buffering on`: nginx takes the whole zip before it passes it
on. A slow or broken upload then stays with nginx, the service gets the zip
in one piece, and an upload that breaks off does not use up its token.
nginx needs room for a zip while it comes in, 32 MiB for each upload at a
time (`client_body_temp_path`). The location repeats every line of the
general one, the proxy lines above all: the service knows by `X-Real-IP`
that a request came from outside, and `/v1/feedback/export.csv` lies under
the same prefix.
