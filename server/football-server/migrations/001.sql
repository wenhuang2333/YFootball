CREATE TABLE ops_state(id integer PRIMARY KEY CHECK(id=1),payload jsonb NOT NULL);
INSERT INTO ops_state VALUES(1,'{}');
