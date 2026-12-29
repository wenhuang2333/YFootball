package main

import (
	"time"

	"github.com/gin-gonic/gin"
)

const exchangePrice int64 = 10000

func playerExchange(c *gin.Context) {
	var p struct {
		Venue    string `json:"venue"`
		Revision int    `json:"revision"`
		Date     string `json:"date_str"`
	}
	if c.ShouldBindJSON(&p) != nil || !knownVenue(p.Venue) || len(p.Date) > 80 {
		fail(c, 400, "交流目的地无效")
		return
	}
	mu.Lock()
	defer mu.Unlock()
	syncState()
	u, _, ok := requirePlayerLocked(c, time.Now().UTC())
	if !ok {
		return
	}
	cs := u.ClubState
	if !u.ClubLocked || u.ClubID == "" || cs == nil || p.Venue == careerGround(u.ClubID, homeVenue(cs)) {
		fail(c, 400, "请选择其他球场")
		return
	}
	if p.Revision != u.Revision || p.Revision <= 0 {
		fail(c, 409, "账号进度已更新，请重新同步")
		return
	}
	balance := toInt64Any(cs["balance_eur"], 0)
	spent := toInt64Any(cs["total_spent_eur"], 0)
	list, _ := cs["venue_passes"].([]any)
	receipt := func() {
		c.JSON(200, H{"venue": p.Venue, "revision": u.Revision, "balance_eur": balance, "total_spent_eur": spent})
	}
	for _, v := range list {
		if v == p.Venue {
			receipt()
			return
		}
	}
	if balance < exchangePrice {
		fail(c, 400, "余额不足")
		return
	}
	balance -= exchangePrice
	spent += exchangePrice
	cs["venue_passes"] = append(list, p.Venue)
	cs["balance_eur"], cs["total_spent_eur"] = balance, spent
	entries, _ := cs["ledger_history"].([]any)
	if len(entries) > 39 {
		entries = entries[:39]
	}
	cs["ledger_history"] = append([]any{H{"date_str": p.Date, "category": "球场交流", "delta_eur": -exchangePrice, "balance_after": balance}}, entries...)
	u.Revision++
	if save() != nil {
		load()
		fail(c, 500, "保存交流资格失败")
		return
	}
	receipt()
}
