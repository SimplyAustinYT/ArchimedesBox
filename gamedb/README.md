# Game database

The Archimedes game database (game recognition, original controls, suggested
controller layouts, how to start each game) lives in its own public
repository: https://github.com/SimplyAustinYT/archimedes-gamedb

Builds include the latest signed release here as `archimedes-games.json`
(put there by `tools/fetch_gamedb.sh`). Archimedes' Box then fetches newer
signed releases by itself, at most once a day (setting `update_gamedb`).

Controls settings only, provided as is without warranty; use at your own risk.
