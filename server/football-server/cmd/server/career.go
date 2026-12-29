package main

import (
	"fmt"
	"strings"
)

// Old saves can contain a relative media URL. Keep the asset identity only.
func migrateCardKeys(club map[string]any) {
	entries, _ := club["owned_players"].([]any)
	for _, entry := range entries {
		card, _ := entry.(map[string]any)
		if url, ok := card["art_url"].(string); ok {
			if path, found := strings.CutPrefix(url, "/api/v1/media/"); found {
				key, _, _ := strings.Cut(path, "?")
				if len(key) == 64 {
					card["art_key"] = key
				}
			}
			delete(card, "art_url")
		}
	}
}

var fixedGround = map[string]string{
	"100": "old_trafford", "109": "bernabeu", "108": "camp_nou",
	"119": "san_siro", "121": "san_siro", "127": "munich",
}

func careerGround(club, choice string) string {
	if ground := fixedGround[club]; ground != "" {
		return ground
	}
	return choice
}

// Sample without replacement. The legacy starter_database has no three-star cards.
func starterSquad() ([]RosterPlayerV2, error) {
	groups := map[string][]RosterPlayerV2{}
	seen := map[int]bool{}
	for _, roster := range rostersV2Map {
		for _, p := range roster {
			if p.Star != 3 || p.IsPlaceholder || p.ID <= 0 || seen[p.ID] {
				continue
			}
			seen[p.ID] = true
			groups[p.Zone] = append(groups[p.Zone], p)
		}
	}
	var squad []RosterPlayerV2
	for _, q := range []struct {
		zone  string
		count int
	}{{"GK", 3}, {"DEF", 8}, {"MID", 7}, {"ATT", 5}} {
		pool := groups[q.zone]
		if len(pool) < q.count {
			return nil, fmt.Errorf("普通三星球员不足 (%s)，请检查 club_rosters.json", q.zone)
		}
		for i := 0; i < q.count; i++ {
			j := i + int(cryptoIntn(int64(len(pool)-i)))
			pool[i], pool[j] = pool[j], pool[i]
			squad = append(squad, pool[i])
		}
	}
	return squad, nil
}

func winningReport(cs map[string]any) bool {
	r, ok := cs["last_match"].(map[string]any)
	if !ok || r["event"] == true {
		return false
	}
	id, _ := r["id"].(string)
	a, b := toInt64Any(r["goals_for"], -1), toInt64Any(r["goals_against"], -1)
	if id == "" || a < 0 || b < 0 {
		return false
	}
	return a > b || (a == b && toInt64Any(r["kicks_for"], 0) > toInt64Any(r["kicks_against"], 0))
}

// Only the server can advance or spend the voucher. Old snapshots cannot re-arm it.
func mergeFirstWin(old, next map[string]any) {
	stage, _ := old["first_win_ten"].(string)
	if stage == "" && toInt64Any(old["total_matches_won"], 0) > 0 {
		stage = "spent"
	}
	if stage == "" && winningReport(next) && toInt64Any(next["total_matches_won"], 0) > toInt64Any(old["total_matches_won"], 0) {
		stage = "ready"
	}
	next["first_win_ten"] = stage
}

// A special card can only enter the inventory via a server award. General
// updates may train or release it but may not mint it or change its identity.
func validInventory(old, next map[string]any, current bool) bool {
	before, _ := old["owned_players"].([]any)
	after, _ := next["owned_players"].([]any)
	if len(before) >= 11 && len(after) < 11 || !current && len(after) < len(before) {
		return false
	}
	issued := map[string]map[string]any{}
	for _, entry := range before {
		card, _ := entry.(map[string]any)
		if id, _ := card["server_card_id"].(string); id != "" {
			issued[id] = card
		}
	}
	for _, entry := range after {
		card, ok := entry.(map[string]any)
		if !ok {
			return false
		}
		id, _ := card["server_card_id"].(string)
		if id == "" {
			series, _ := card["series"].(string)
			art, _ := card["art_url"].(string)
			key, _ := card["art_key"].(string)
			if series != "" && series != "普通" || key != "" || art != "" || card["is_history"] == true {
				return false
			}
			continue
		}
		original := issued[id]
		if original == nil || toInt64Any(original["id"], -1) != toInt64Any(card["id"], 0) {
			return false
		}
		delete(card, "art_key")
		delete(card, "art_url")
		for _, key := range []string{"name_cn", "name_en", "series", "art_key", "card_file", "star", "club_cn", "pos"} {
			if value, ok := original[key]; ok {
				card[key] = value
			}
		}
		delete(issued, id)
	}
	return current || len(issued) == 0
}
