package transcode

import (
	"context"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"os"
	"regexp"
	"strings"
	"time"
	"yfootball/internal/coord"
)

type Job struct{ ID, Attempt, SHA, Purpose string }
type Result struct {
	Asset, Error string
	Variants     []Variant
}

const folder = "data/jobs/"

func (j Job) prefix() string { return folder + j.ID + "-" + j.Attempt }
func write(name string, v any) error {
	raw, e := json.Marshal(v)
	if e != nil {
		return e
	}
	f, e := os.CreateTemp(folder, "pending-")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	_, e = f.Write(raw)
	closeErr := f.Close()
	if e != nil {
		return e
	}
	if closeErr != nil {
		return closeErr
	}
	return os.Rename(f.Name(), name)
}
func (j Job) Submit() error {
	if e := os.MkdirAll(folder, 0700); e != nil {
		return e
	}
	path := j.prefix() + ".job"
	if _, e := os.Stat(path); e == nil {
		return nil
	}
	if err := write(path, j); err != nil {
		return err
	}
	coord.Notify("jobs", j.Attempt)
	return nil
}
func (j Job) Result() (Result, bool) {
	var r Result
	b, e := os.ReadFile(j.prefix() + ".result")
	if e != nil || json.Unmarshal(b, &r) != nil {
		return r, false
	}
	return r, true
}
func (j Job) Clean() { os.Remove(j.prefix() + ".job"); os.Remove(j.prefix() + ".result") }
func (j Job) process() (out Result) {
	defer func() {
		if recover() != nil {
			out = Result{Error: "图片解码异常"}
		}
	}()
	b, e := os.ReadFile("data/stage-" + j.ID)
	if e != nil || fmt.Sprintf("%x", sha256.Sum256(b)) != j.SHA {
		return Result{Error: "暂存文件缺失或内容变更"}
	}
	k, vs, e := Process(b, j.Purpose)
	if e != nil {
		return Result{Error: e.Error()}
	}
	for _, v := range vs {
		file, err := os.ReadFile(fmt.Sprintf("data/%s%d.webp", k, v.Size))
		if err != nil || fmt.Sprintf("%x", sha256.Sum256(file)) != v.Hash {
			return Result{Error: fmt.Sprintf("%d 档回读校验失败", v.Size)}
		}
	}
	return Result{Asset: k, Variants: vs}
}

var valid = regexp.MustCompile("^[0-9a-f]{32}-[0-9a-f]{32}\\.job$")

func attempt(name string) bool {
	var j Job
	b, e := os.ReadFile(folder + name)
	if e != nil || json.Unmarshal(b, &j) != nil || j.prefix()+".job" != folder+name {
		return false
	}
	if _, ok := j.Result(); ok {
		return false
	}
	release, ok := coord.Lease("media:"+j.SHA+":"+j.Purpose, 2*time.Minute)
	if !ok {
		return false
	}
	defer release()
	lock := j.prefix() + ".lock"
	if st, e := os.Stat(lock); e == nil && time.Since(st.ModTime()) > 2*time.Minute {
		os.Remove(lock)
	}
	f, e := os.OpenFile(lock, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return false
	}
	f.Close()
	defer os.Remove(lock)
	if _, e = os.Stat(folder + name); e != nil {
		return false
	}
	if _, ok := j.Result(); ok {
		return false
	}
	out := j.process()
	if write(j.prefix()+".result", out) != nil {
		return false
	}
	coord.Notify("results", j.Attempt)
	return true
}
func Run(ctx context.Context) error {
	if err := os.MkdirAll(folder, 0700); err != nil {
		return err
	}
	go func() {
		ticker := time.NewTicker(4 * time.Second)
		defer ticker.Stop()
		for {
			os.WriteFile(folder+"heartbeat", []byte(time.Now().UTC().String()), 0600)
			select {
			case <-ctx.Done():
				return
			case <-ticker.C:
			}
		}
	}()
	wake := coord.Wake(ctx, "jobs")
	for ctx.Err() == nil {
		entries, e := os.ReadDir(folder)
		if e != nil {
			return e
		}
		worked := false
		for _, entry := range entries {
			if strings.HasSuffix(entry.Name(), ".job") && valid.MatchString(entry.Name()) && attempt(entry.Name()) {
				worked = true
				break
			}
		}
		if !worked {
			select {
			case <-ctx.Done():
				return nil
			case <-wake:
			case <-time.After(time.Second):
			}
		}
	}
	return nil
}
