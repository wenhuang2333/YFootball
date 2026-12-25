BEGIN;
ALTER TABLE ops_state ADD COLUMN revision bigint NOT NULL DEFAULT 0;
CREATE TABLE ops_revision(
 object_id text NOT NULL, kind text NOT NULL, version integer NOT NULL,
 form jsonb NOT NULL, deep bytea CHECK(deep IS NULL OR octet_length(deep)=928),
 PRIMARY KEY(object_id,version)
);
CREATE TABLE ops_head(
 object_id text PRIMARY KEY,kind text NOT NULL,version integer NOT NULL,
 edit_rev integer NOT NULL, control_rev integer NOT NULL,
 draft jsonb, paused boolean NOT NULL, ended boolean NOT NULL, disabled boolean NOT NULL
);
CREATE TABLE ops_media_ref(
 object_id text NOT NULL,version integer NOT NULL,asset text NOT NULL,
 PRIMARY KEY(object_id,version,asset),
 FOREIGN KEY(object_id,version) REFERENCES ops_revision
);
CREATE TABLE ops_audit(seq bigint PRIMARY KEY,entry jsonb NOT NULL);
CREATE TABLE ops_receipt(request_key text PRIMARY KEY,request_hash text NOT NULL,result jsonb NOT NULL);
CREATE INDEX ops_kind ON ops_head(kind,disabled);
CREATE INDEX ops_media_asset ON ops_media_ref(asset);
CREATE INDEX ops_person ON ops_revision((form->>'Person')) WHERE kind='players';
CREATE VIEW ops_current AS SELECT h.*,r.form FROM ops_head h JOIN ops_revision r USING(object_id,version);
COMMIT;
