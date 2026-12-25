package coord

import (
	"github.com/alicebob/miniredis/v2"
	"testing"
	"time"
)

func TestCoordination(t *testing.T) {
	srv := miniredis.RunT(t)
	t.Setenv("REDIS_URL", "redis://"+srv.Addr())
	Init()
	defer func() { Client.Close(); Client = nil }()
	release, ok := Lease("job", time.Second)
	if !ok {
		t.Fatal("first lease")
	}
	if _, ok = Lease("job", time.Second); ok {
		t.Fatal("double claim")
	}
	srv.FastForward(2 * time.Second)
	next, ok := Lease("job", time.Second)
	if !ok {
		t.Fatal("expired lease")
	}
	release()
	if _, ok = Lease("job", time.Second); ok {
		t.Fatal("stale release removed new lease")
	}
	next()
	Put("v", "snapshot", time.Minute)
	if Get("v") != "snapshot" {
		t.Fatal("read")
	}
	for i := 0; i < 10; i++ {
		if Limited("ip") {
			t.Fatal("early throttle")
		}
	}
	if !Limited("ip") {
		t.Fatal("limit bypass")
	}
	srv.FastForward(61 * time.Second)
	if Limited("ip") || Get("v") != "" {
		t.Fatal("ttl")
	}
	if !Emit("a", "hello") || !Emit("a", "hello") || Client.XLen(ctx, key("{catalog}:stream")).Val() != 1 {
		t.Fatal("outbox dedup")
	}
	srv.Close()
	if _, ok = Lease("disconnected", time.Second); !ok || Get("v") != "" {
		t.Fatal("outage must fall back")
	}
}
