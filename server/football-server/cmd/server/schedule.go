package main

import (
	"fmt"
	"slices"
	"time"
)

func schedulePreview(i *Item, input Form, reason, user string, now time.Time) (Form, H, string) {
	v := i.Versions[len(i.Versions)-1]
	if i.Ended || !now.Before(v.End) || i.Draft != nil {
		return v, nil, "请先处理草稿，已结束不可改期"
	}
	if input.Notice.IsZero() {
		input.Notice = input.Start
	}
	if input.Notice.After(input.Start) || !input.Start.Before(input.End) || input.End.Sub(input.Start) > 3660*24*time.Hour {
		return v, nil, "档期无效"
	}
	if now.Before(v.Start) {
		if input.Start.Before(now) {
			return v, nil, "开始时间不可倒签"
		}
	} else if !input.Notice.Equal(v.Notice) || !input.Start.Equal(v.Start) || !input.End.After(v.End) {
		return v, nil, "已开放仅可延长"
	}
	collisions := []string{}
	for _, x := range state.Items {
		if x.ID == i.ID || x.Ended || len(x.Versions) == 0 || x.Kind != "events" && x.Kind != "pools" {
			continue
		}
		f := x.Versions[len(x.Versions)-1]
		if f.Start.Before(input.End) && f.End.After(input.Start) {
			collisions = append(collisions, f.Name)
		}
	}
	slices.Sort(collisions)
	digest := hash(user, i.ID, i.Control, len(i.Versions), v, input.Notice, input.Start, input.End, reason, collisions)
	out := H{"before": []time.Time{v.Notice, v.Start, v.End}, "after": []time.Time{input.Notice, input.Start, input.End}, "digest": digest, "duration": fmt.Sprint(input.End.Sub(input.Start)), "overlaps": collisions}
	v.Notice, v.Start, v.End = input.Notice, input.Start, input.End
	return v, out, ""
}
func observe(v Form, now time.Time) string {
	if now.Before(v.Notice) {
		return "未公开"
	}
	if now.Before(v.Start) {
		return "预告"
	}
	if now.Before(v.End) {
		return "开放中"
	}
	return "已结束"
}
