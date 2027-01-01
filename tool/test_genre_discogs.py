#!/usr/bin/env python3
"""genre_discogs.py on releases made up here: what is found of a tune, and
what is not taken for it."""

import gzip
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from xml.sax.saxutils import escape

import genre_discogs

HERE = os.path.dirname(os.path.abspath(__file__))


def release(number, artist, title, tracks, genres, styles, master=0, kinds=()):
	"""Its XML as Discogs writes it; a track is a title, or one with its artist."""
	def by(names):
		return "<artists>" + "".join(f"<artist><id>1</id><name>{escape(n)}</name><anv></anv></artist>" for n in names) + "</artists>"
	listed = "".join(f"<track><position>{k + 1}</position><title>{escape(t[0])}</title><duration>{t[2] if len(t) > 2 else ''}</duration>{by([t[1]]) if len(t) > 1 and t[1] else ''}</track>" for k, t in enumerate(tracks))
	return (f'<release id="{number}" status="Accepted">{by([artist])}<title>{escape(title)}</title>'
	        f'<formats><format name="CD" qty="1" text=""><descriptions>{"".join(f"<description>{k}</description>" for k in kinds)}</descriptions></format></formats>'
	        f'<genres>{"".join(f"<genre>{escape(g)}</genre>" for g in genres)}</genres><styles>{"".join(f"<style>{escape(s)}</style>" for s in styles)}</styles>'
	        f'<released>1999-00-00</released>{f"<master_id>{master}</master_id>" if master else ""}<tracklist>{listed}</tracklist></release>')


RELEASES = [
	release(1, "Björk & Co (2)", "Ett", [("Night Drive", "", "5:00"), ("Night Drive (Some One Remix)", "")], ["Electronic"], ["Deep House"], 9),
	release(2, "Björk & Co (2)", "Ett", [("Night Drive (Original Mix)", "", "5:02")], ["Electronic"], ["Techno"], 9),
	release(3, "Björk & Co", "Two", [("Night Drive", "")], ["Electronic"], ["Deep House"]),
	release(4, "Various", "Hits", [("Night Drive", "Björk & Co"), ("Only Here", "The Lone One")], ["Rock", "Pop"], ["Ska"], 0, ["Compilation"]),
	release(5, "Another", "Same Title", [("Night Drive", "")], ["Jazz"], ["Bebop"]),
	release(6, "Shouters", "Loud", [("Shout", "")], ["Rock"], ["Hardcore"]),
	release(8, "Forever", "Forever", [("Forever", "", "4:00")], ["Rock"], ["Heavy Metal"]),
	release(7, "Mixed Up", "Both", [("Blend", "", "3:20")], ["Electronic", "Rock"], ["Hardcore"]),
]
TUNES = {
	"/m/a/01 - Björk & Co - Night Drive.flac": {"artist": "", "title": "", "genre": "Polka", "length_us": 301000000},
	"/m/a/x.mp3": {"artist": "Bjork", "title": "Night Drive (Someone Else Remix)"},
	"/m/a/Björk_&_Co_-_Night_Drive_(Some_One_Remix)_[abc-DEF_123].webm": {},
	"/m/The Lone One/Only Here.mp3": {},
	"/m/b/Nobody - Night Drive.mp3": {},
	"/m/Forever/02. Stan - Forever.flac": {"length_us": 240000000},
	"/m/c/Mixed Up - Blend (Original Mix).mp3": {"length_us": 400000000},
	"/m/b/Blend.mp3": {"artist": "Mixed Up", "title": "Blend"},
}


class genre_discogs_test(unittest.TestCase):
	@classmethod
	def setUpClass(cls):
		cls.dir = tempfile.TemporaryDirectory()
		cls.addClassCleanup(cls.dir.cleanup)
		at = cls.dir.name
		with gzip.open(at + "/r.xml.gz", "wt", encoding="utf-8") as f:
			f.write("<releases>\n" + "\n".join(RELEASES) + "\n</releases>\n")
		store = sqlite3.connect(at + "/store.db")
		store.execute("CREATE TABLE tags (path TEXT PRIMARY KEY, data TEXT)")
		store.executemany("INSERT INTO tags VALUES (?, ?)", [(p, json.dumps(t)) for p, t in TUNES.items()])
		store.commit()
		store.close()
		for args in (["read", at + "/r.xml.gz", at + "/out", "--workers", "2"], ["match", at + "/out", at + "/store.db", at + "/labels", "--workers", "2"]):
			subprocess.run([sys.executable, HERE + "/genre_discogs.py", *args], check=True, stdout=subprocess.DEVNULL, timeout=60)
		with open(at + "/labels") as f:
			cls.said = {one["path"]: one for one in map(json.loads, f)}
		cls.paths = list(TUNES)

	def test_a_works_pressings_count_once_and_a_compilation_not(self):
		one = self.said[self.paths[0]]
		self.assertEqual((one["by"], one["works"], one["seconds_off"], one["year"]), ("own", 2, 1, 1999))
		self.assertEqual(one["styles"], {"Electronic---Deep House": 0.75, "Electronic---Techno": 0.25})
		self.assertEqual(one["genres"], {"Electronic": 1})

	def test_another_remix_is_told_by_the_original_and_says_so(self):
		self.assertEqual(self.said[self.paths[1]]["by"], "other")
		self.assertEqual(self.said[self.paths[2]]["by"], "own")
		self.assertEqual(self.said[self.paths[2]]["releases"], [1])

	def test_an_artist_named_by_the_folder_alone(self):
		self.assertEqual(self.said[self.paths[3]]["by"], "compiled")

	def test_the_same_title_of_another_is_not_it(self):
		self.assertNotIn(self.paths[4], self.said)

	def test_the_style_its_artist_is_mostly_called_by_is_shown(self):
		def one(path, **styles):
			return {"path": path, "artist": "a", "genres": {"Electronic": 1}, "styles": {f"Electronic---{k}": v for k, v in styles.items()}}
		lines = [one("1", House=0.5, Techno=0.5), one("2", House=1), one("3", House=0.2, Techno=0.2, Dub=0.2, Trance=0.2, Ambient=0.2), one("4")]
		genre_discogs.name_them(lines)
		self.assertEqual([one["genre"] for one in lines], ["House", "House", "Electronic", "Electronic"])
		self.assertEqual(self.said["/m/b/Blend.mp3"]["genre"], "Hardcore Punk")

	def test_the_family_is_settled_before_the_style(self):
		def one(path, **styles):
			return {"path": path, "artist": path, "genres": {"Electronic": 1}, "styles": {f"Electronic---{k.replace('_', ' ')}": v for k, v in styles.items()}}
		lines = [
			one("split", House=0.24, Deep_House=0.2, Tech_House=0.16, Techno=0.4),
			one("known", House=0.75, UK_Garage=0.25), one("hardly", House=0.9, UK_Garage=0.1), one("plain", House=1),
			one("breaks", Breakbeat=0.6, House=0.4),
		]
		genre_discogs.name_them(lines)
		self.assertEqual([(one["genre"], one["family"], one["unsure"]) for one in lines], [
			("House", "House", ["Techno"]),
			# House is what those who do not know garage call it.
			("UK Garage", "UK Garage", ["House"]), ("House", "House", []), ("House", "House", []),
			("Breakbeat", "", []),
		])

	def test_a_folder_called_as_the_title_names_no_artist(self):
		self.assertNotIn("/m/Forever/02. Stan - Forever.flac", self.said)

	def test_one_twice_as_long_is_another_version(self):
		self.assertEqual(self.said["/m/c/Mixed Up - Blend (Original Mix).mp3"]["by"], "other")

	def test_a_style_goes_with_the_genre_it_mostly_has(self):
		self.assertEqual(self.said["/m/b/Blend.mp3"]["styles"], {"Rock---Hardcore": 1})


if __name__ == "__main__":
	unittest.main()
