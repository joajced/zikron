CREATE TABLE deck_options_groups (
  id INTEGER PRIMARY KEY,
  config TEXT NOT NULL CHECK (CASE WHEN json_valid(config) THEN json_type(config) = 'object' ELSE 0 END)
);

CREATE TABLE decks (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  date_created INTEGER NOT NULL,
  date_modified INTEGER NOT NULL,
  icon TEXT NOT NULL DEFAULT '' CHECK (length(icon) <= 10 AND instr(icon, char(0)) = 0),
  deck_options_group_id INTEGER NOT NULL REFERENCES deck_options_groups(id)
);

CREATE TABLE templates (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  sort_field_id TEXT,
  front_field_ids TEXT NOT NULL DEFAULT '[]' CHECK (json_valid(front_field_ids) AND json_type(front_field_ids) = 'array'),
  FOREIGN KEY (id, sort_field_id) REFERENCES template_fields(template_id, id)
    DEFERRABLE INITIALLY DEFERRED
);

CREATE TABLE IF NOT EXISTS template_metadata (
  template_id INTEGER PRIMARY KEY REFERENCES templates(id) ON DELETE CASCADE,
  built_in_key TEXT UNIQUE,
  revision TEXT NOT NULL DEFAULT ''
);

CREATE TABLE template_fields (
  id TEXT PRIMARY KEY NOT NULL,
  template_id INTEGER NOT NULL REFERENCES templates(id),
  name TEXT NOT NULL,
  position INTEGER NOT NULL CHECK (position >= 0),
  UNIQUE (template_id, name),
  UNIQUE (template_id, position),
  UNIQUE (template_id, id)
);

CREATE TABLE cards (
  id TEXT PRIMARY KEY NOT NULL,
  deck_id INTEGER NOT NULL REFERENCES decks(id),
  date_created INTEGER NOT NULL,
  date_modified INTEGER NOT NULL,
  template_id INTEGER NOT NULL REFERENCES templates(id),
  fields TEXT NOT NULL CHECK (CASE WHEN json_valid(fields) THEN json_type(fields) = 'object' ELSE 0 END),
  tags TEXT NOT NULL CHECK (CASE WHEN json_valid(tags) THEN json_type(tags) = 'array' ELSE 0 END),
  sort_field TEXT NOT NULL,
  review_phase INTEGER NOT NULL DEFAULT 0 CHECK (review_phase IN (0, 1, 2)),
  learning_step INTEGER CHECK (learning_step IS NULL OR (typeof(learning_step) = 'integer' AND learning_step BETWEEN 0 AND 2147483647)),
  memory_state TEXT CHECK (memory_state IS NULL OR
    CASE WHEN json_valid(memory_state) THEN json_type(memory_state) = 'object' ELSE 0 END),
  due_date INTEGER,
  last_review_date INTEGER,
  CHECK ((memory_state IS NULL) = (last_review_date IS NULL))
);

CREATE TABLE card_browse_text (
  card_id TEXT PRIMARY KEY NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
  answer TEXT NOT NULL,
  search_sort_field TEXT NOT NULL,
  search_answer TEXT NOT NULL
);

CREATE TABLE review_history (
  id TEXT PRIMARY KEY NOT NULL,
  card_id TEXT NOT NULL REFERENCES cards(id) ON DELETE CASCADE,
  review_date INTEGER NOT NULL,
  grade INTEGER NOT NULL CHECK (grade IN (1, 2, 3, 4)),
  previous_phase INTEGER CHECK (previous_phase IN (0, 1, 2)),
  completed_phase INTEGER CHECK (completed_phase IN (0, 2))
);

CREATE UNIQUE INDEX decks_options_group ON decks(deck_options_group_id);
CREATE INDEX cards_deck_id ON cards(deck_id, date_created, id);
CREATE INDEX cards_template_id ON cards(template_id, date_created, id);
CREATE INDEX cards_sort_field ON cards(sort_field, id);
CREATE INDEX cards_due_date ON cards(due_date);
CREATE INDEX cards_deck_due_date ON cards(deck_id, due_date, id);
CREATE INDEX cards_deck_new ON cards(deck_id, date_created, id) WHERE due_date IS NULL;
CREATE INDEX review_history_card_id ON review_history(card_id, review_date, id);

CREATE INDEX review_history_review_date ON review_history(review_date);

PRAGMA user_version = 13;