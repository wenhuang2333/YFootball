package main

// A holding is identified by its position in this snapshot. Two cards may
// represent the same player. Only the XI and the bench reserve numbers.
// Leave initial states without a saved lineup for the client's auto picker.
func reconcileShirtNumbers(state map[string]any) {
	cards, ok := state["owned_players"].([]any)
	xi, ready := state["starting_xi"].([]any)
	bench, seated := state["bench_indices"].([]any)
	if !ok || !ready || !seated || len(xi) != 11 || len(bench) > 12 {
		return
	}

	validInt := func(v any) int {
		n := int(toInt64Any(v, -1))
		if d, ok := v.(float64); ok && d != float64(n) {
			return -1
		}
		return n
	}
	registered := make([]map[string]any, 0, len(xi)+len(bench))
	seen := make(map[int]bool)
	for _, group := range [][]any{xi, bench} {
		for _, idx := range group {
			i := validInt(idx)
			if i < 0 || i >= len(cards) || seen[i] {
				return
			}
			card, ok := cards[i].(map[string]any)
			if !ok || card == nil {
				return
			}
			seen[i] = true
			registered = append(registered, card)
		}
	}

	var used, prior [100]bool
	for i, item := range cards {
		if card, ok := item.(map[string]any); ok && card != nil {
			n := validInt(card["shirt_number"])
			if n > 0 && n <= 99 {
				prior[n] = true
			}
			if !seen[i] {
				card["shirt_number"] = 0
			}
		}
	}
	// Retain every valid survivor before allocating a number to a newcomer.
	for _, card := range registered {
		n := validInt(card["shirt_number"])
		if n < 1 || n > 99 || used[n] {
			card["shirt_number"] = 0
			continue
		}
		used[n] = true
		card["shirt_number"] = n
	}
	for _, card := range registered {
		if card["shirt_number"] != 0 {
			continue
		}
		for pass := 0; pass < 2 && card["shirt_number"] == 0; pass++ {
			for n := 1; n <= 99; n++ {
				if !used[n] && (pass == 1 || !prior[n]) {
					used[n] = true
					card["shirt_number"] = n
					break
				}
			}
		}
	}
}
