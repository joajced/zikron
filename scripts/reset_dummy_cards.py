"""Recreate 60 dummy review cards in Zikron's Default deck."""

import argparse
from contextlib import closing
import json
from pathlib import Path
import sqlite3
import time


DEFAULT_DATABASE = Path(__file__).resolve().parents[1] / "data" / "zikron.sqlite3"
FIXTURE_TAG = "zikron-dummy-seed"


def reset_dummy_cards(db: sqlite3.Connection) -> int:
    db.execute("PRAGMA foreign_keys = ON")
    with db:
        db.execute("BEGIN IMMEDIATE")
        if db.execute("PRAGMA user_version").fetchone()[0] != 13:
            raise ValueError("Expected an initialized Zikron database with schema version 13.")
        if not db.execute("SELECT 1 FROM decks WHERE id = 1").fetchone():
            raise ValueError("The Default deck is missing.")

        template = db.execute(
            """SELECT t.id, t.sort_field_id, t.front_field_ids
               FROM templates AS t
               JOIN template_metadata AS m ON m.template_id = t.id
               WHERE m.built_in_key = 'basic'"""
        ).fetchone()
        if template is None:
            raise ValueError("The built-in Basic template is missing.")
        template_id, sort_field_id, front_field_ids = template
        fields = db.execute(
            "SELECT id FROM template_fields WHERE template_id = ? ORDER BY position",
            (template_id,),
        ).fetchall()
        if len(fields) != 2 or json.loads(front_field_ids) not in ([], [fields[0][0]]):
            raise ValueError("The Basic template must have two fields with the first on the front.")
        (front_id,), (back_id,) = fields

        cards = []
        browse_text = []
        stamp = int(time.time())
        tags = json.dumps([FIXTURE_TAG])
        for number in range(1, 61):
            group, offset = divmod(number - 1, 10)
            left, right = group + 2, offset + 1
            card_id = f"d0214ca4-bbe9-4599-950d-{number:012x}"
            front = f"Dummy {number:02d}. What is {left} times {right}?"
            back = str(left * right)
            sort_text = back if sort_field_id == back_id else front
            content = json.dumps({front_id: front, back_id: back})
            cards.append((card_id, stamp, stamp, template_id, content, tags, sort_text))
            browse_text.append((card_id, back, sort_text.lower(), back.lower()))

        ids = tuple(card[0] for card in cards)
        placeholders = ", ".join("?" for _ in ids)
        existing = db.execute(f"SELECT id, tags FROM cards WHERE id IN ({placeholders})", ids)
        for card_id, stored_tags in existing:
            if FIXTURE_TAG not in json.loads(stored_tags):
                raise ValueError(f"Card {card_id} already exists without the dummy tag.")

        # Deleting these fixtures also removes their history and Browse entries.
        db.execute(f"DELETE FROM cards WHERE id IN ({placeholders})", ids)
        db.executemany(
            """INSERT INTO cards
               (id, deck_id, date_created, date_modified, template_id, fields, tags, sort_field)
               VALUES (?, 1, ?, ?, ?, ?, ?, ?)""",
            cards,
        )
        db.executemany(
            """INSERT INTO card_browse_text (card_id, answer, search_sort_field, search_answer)
               VALUES (?, ?, ?, ?)""",
            browse_text,
        )
        return len(cards)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--database", type=Path, default=DEFAULT_DATABASE, help="Zikron SQLite database path")
    args = parser.parse_args()
    path = args.database.resolve()
    try:
        # Open an existing database so a wrong path cannot create an empty one.
        with closing(sqlite3.connect(path.as_uri() + "?mode=rw", uri=True, timeout=5)) as db:
            count = reset_dummy_cards(db)
    except (sqlite3.Error, ValueError) as error:
        parser.exit(1, f"Could not reset dummy cards in {path}: {error}\n")
    print(f"Default deck now has {count} new dummy cards.")


if __name__ == "__main__":
    main()
