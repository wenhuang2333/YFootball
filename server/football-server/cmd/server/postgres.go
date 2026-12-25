package main

import (
	"encoding/binary"
	"encoding/json"
	"fmt"
	"gorm.io/gorm"
	"math"
)

var generation int64
var persisted = map[string]string{}
var auditCount int

func encoded(v any) string { b, _ := json.Marshal(v); return string(b) }
func project(b []byte) error {
	pending := map[string]string{}
	err := db.Transaction(func(tx *gorm.DB) error {
		r := tx.Exec("UPDATE ops_state SET payload=?::jsonb, revision=revision+1 WHERE id=1 AND revision=?", string(b), generation)
		if r.Error != nil {
			return r.Error
		}
		if r.RowsAffected != 1 {
			return fmt.Errorf("concurrent state change")
		}
		for _, i := range state.Items {
			tag := fmt.Sprintf("%d/%d", i.Edit, i.Control)
			if persisted[i.ID] == tag {
				continue
			}
			for j, v := range i.Versions {
				var deep []byte
				if len(v.D) == 232 {
					deep = make([]byte, 928)
					for k, x := range v.D {
						binary.LittleEndian.PutUint32(deep[k*4:], math.Float32bits(float32(x)))
					}
				}
				r = tx.Exec("INSERT INTO ops_revision VALUES(?,?,?,?::jsonb,?) ON CONFLICT DO NOTHING", i.ID, i.Kind, j+1, encoded(v), deep)
				if r.Error != nil {
					return r.Error
				}
				if r.RowsAffected == 0 {
					continue
				}
				refs := []string{v.Asset}
				for _, s := range v.Stages {
					refs = append(refs, s.Asset, s.Badge)
				}
				for _, k := range refs {
					if k != "" {
						if e := tx.Exec("INSERT INTO ops_media_ref VALUES(?,?,?) ON CONFLICT DO NOTHING", i.ID, j+1, k).Error; e != nil {
							return e
						}
					}
				}
			}
			if e := tx.Exec("INSERT INTO ops_head VALUES(?,?,?,?,?,NULLIF(?::jsonb,'null'::jsonb),?,?,?) ON CONFLICT(object_id) DO UPDATE SET version=excluded.version,edit_rev=excluded.edit_rev,control_rev=excluded.control_rev,draft=excluded.draft,paused=excluded.paused,ended=excluded.ended,disabled=excluded.disabled", i.ID, i.Kind, len(i.Versions), i.Edit, i.Control, encoded(i.Draft), i.Paused, i.Ended, i.Disabled).Error; e != nil {
				return e
			}
			pending[i.ID] = tag
		}
		for j := auditCount; j < len(state.Logs); j++ {
			if e := tx.Exec("INSERT INTO ops_audit VALUES(?,?::jsonb) ON CONFLICT DO NOTHING", j+1, encoded(state.Logs[j])).Error; e != nil {
				return e
			}
		}
		for k, r := range state.Receipts {
			if persisted["r"+k] != "" {
				continue
			}
			if e := tx.Exec("INSERT INTO ops_receipt VALUES(?,?,?::jsonb) ON CONFLICT DO NOTHING", k, r.Hash, encoded(r.Result)).Error; e != nil {
				return e
			}
			pending["r"+k] = "1"
		}
		return nil
	})
	if err == nil {
		generation++
		auditCount = len(state.Logs)
		for k, v := range pending {
			persisted[k] = v
		}
	}
	return err
}
