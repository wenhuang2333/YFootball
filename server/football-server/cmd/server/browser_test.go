package main

import (
	"github.com/alicebob/miniredis/v2"
	"github.com/gin-gonic/gin"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
	"yfootball/internal/coord"
)

func setupTestRedis(t *testing.T) *miniredis.Miniredis {
	t.Helper()
	previous := coord.Client
	redis := miniredis.RunT(t)
	t.Setenv("REDIS_URL", "redis://"+redis.Addr())
	t.Setenv("REDIS_NAMESPACE", "")
	coord.Init()
	t.Cleanup(func() {
		coord.Client.Close()
		coord.Client = previous
	})
	return redis
}

func TestBrowser(t *testing.T) {
	if os.Getenv("YF_BROWSER") != "1" {
		t.Skip()
	}
	web, e := filepath.Abs("../../../admin-web")
	if e != nil {
		t.Fatal(e)
	}
	folder := t.TempDir()
	binary := filepath.Join(folder, "transcoder.exe")
	build := exec.Command("go", "build", "-o", binary, "../transcoder")
	if out, e := build.CombinedOutput(); e != nil {
		t.Fatalf("%s %v", out, e)
	}
	cards, err := filepath.Abs("../../../../YFootball2027Unreal/Content/Data/card_art.tsv")
	if err != nil {
		t.Fatal(err)
	}
	previous, prior := localIdx, specialCards
	t.Cleanup(func() { localIdx, specialCards = previous, prior })
	if _, err := rescanLocalCards(cards); err != nil {
		t.Fatal(err)
	}
	t.Chdir(folder)
	os.Mkdir("data", 0700)
	load()
	t.Setenv("ADMIN_PASSWORD", "")
	t.Setenv("DATABASE_URL", "")
	t.Setenv("LISTEN_ADDR", "")
	setupTestRedis(t)
	t.Setenv("YF_ISOLATED", "1")
	listener, e := net.Listen("tcp", "127.0.0.1:12344")
	if e != nil {
		t.Fatal(e)
	}
	r := gin.New()
	r.Any("/admin/api/v1/*path", handle)
	srv := http.Server{Handler: r}
	go srv.Serve(listener)
	defer srv.Close()
	stop := make(chan struct{})
	done := make(chan struct{})
	go func() { worker(stop); close(done) }()
	process := exec.Command(binary)
	if err := process.Start(); err != nil {
		t.Fatal(err)
	}
	defer func() { process.Process.Kill(); process.Wait() }()
	defer func() { close(stop); <-done }()
	cmd := exec.Command("node", "smoke.mjs")
	cmd.Dir = web
	out, e := cmd.CombinedOutput()
	if e != nil {
		t.Fatalf("%s %v", out, e)
	}
}
