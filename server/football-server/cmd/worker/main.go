// Offline inventory and resumable uploader. No publication or automatic binding.
package main

import (
	"bufio"
	"bytes"
	"crypto/sha256"
	"encoding/json"
	"flag"
	"fmt"
	_ "golang.org/x/image/webp"
	"image"
	_ "image/jpeg"
	_ "image/png"
	"io"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"time"
)

type Row struct {
	Path, Purpose, SHA, Person, Series, Edition, Template, Error, Asset, Duplicate string
	Bytes                                                                          int64
	Width, Height                                                                  int
}

func scan(root, purpose string) error {
	out := json.NewEncoder(os.Stdout)
	seen := map[string]string{}
	return filepath.WalkDir(root, func(path string, d os.DirEntry, e error) error {
		if e != nil {
			return e
		}
		if !d.Type().IsRegular() {
			return nil
		}
		switch strings.ToLower(filepath.Ext(path)) {
		case ".png", ".webp", ".jpg", ".jpeg":
		default:
			return nil
		}
		name, e := filepath.Rel(root, path)
		if e != nil {
			return e
		}
		r := Row{Path: filepath.ToSlash(name), Purpose: purpose}
		f, e := os.Open(path)
		if e != nil {
			r.Error = e.Error()
			return out.Encode(r)
		}
		defer f.Close()
		cfg, _, e := image.DecodeConfig(f)
		if e != nil {
			r.Error = "无法解码"
		}
		r.Width, r.Height = cfg.Width, cfg.Height
		if _, e = f.Seek(0, 0); e != nil {
			return e
		}
		h := sha256.New()
		r.Bytes, e = io.Copy(h, f)
		if e != nil {
			return e
		}
		r.SHA = fmt.Sprintf("%x", h.Sum(nil))
		if first := seen[r.SHA]; first != "" {
			r.Duplicate = first
		} else {
			seen[r.SHA] = r.Path
		}
		if purpose == "card" && (cfg.Width < 900 || cfg.Width*4 != cfg.Height*3) {
			r.Error = "卡面尺寸待复核"
		}
		return out.Encode(r)
	})
}

var client = http.Client{Timeout: 2 * time.Minute, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}

func request(method, path, key string, body io.Reader) (map[string]any, error) {
	r, e := http.NewRequest(method, strings.TrimRight(os.Getenv("YF_API"), "/")+"/admin/api/v1/"+path, body)
	if e != nil {
		return nil, e
	}
	if method != "PUT" {
		r.Header.Set("Authorization", "Bearer "+os.Getenv("YF_TOKEN"))
		r.Header.Set("Content-Type", "application/json")
		r.Header.Set("X-Idempotency-Key", key)
	}
	resp, e := client.Do(r)
	if e != nil {
		return nil, e
	}
	defer resp.Body.Close()
	var out map[string]any
	json.NewDecoder(resp.Body).Decode(&out)
	if resp.StatusCode >= 300 {
		return nil, fmt.Errorf("%d %v", resp.StatusCode, out["error"])
	}
	return out, nil
}
func upload(root *os.Root, r *Row, batch string) error {
	if r.Purpose == "card" {
		return fmt.Errorf("卡面随客户端交付，禁止上传")
	}
	if r.Bytes < 1 || r.Bytes > 16<<20 {
		return fmt.Errorf("超出大小限制")
	}
	f, e := root.Open(r.Path)
	if e != nil {
		return e
	}
	defer f.Close()
	b, e := io.ReadAll(io.LimitReader(f, r.Bytes+1))
	if e != nil {
		return e
	}
	if int64(len(b)) != r.Bytes || fmt.Sprintf("%x", sha256.Sum256(b)) != r.SHA {
		return fmt.Errorf("清单与原件不一致")
	}
	key := fmt.Sprintf("%x", sha256.Sum256([]byte(batch+r.Path+r.SHA+r.Purpose)))
	data, _ := json.Marshal(map[string]any{"Name": r.Path, "Bytes": r.Bytes, "Purpose": r.Purpose, "Batch": batch, "SHA": r.SHA})
	u, e := request("POST", "assets", key, bytes.NewReader(data))
	if e != nil {
		return e
	}
	path := "uploads/" + u["upload_id"].(string)
	for n := range 240 {
		j, e := request("GET", path, "", nil)
		if e != nil {
			return e
		}
		switch j["Status"] {
		case "PENDING":
			u, e = request("POST", path+"/renew", key+time.Now().String(), strings.NewReader("{}"))
			if e != nil {
				return e
			}
			_, e = request("PUT", strings.TrimPrefix(u["put_url"].(string), "/admin/api/v1/"), "", bytes.NewReader(b))
			if e != nil {
				return e
			}
		case "STAGED":
			_, e = request("POST", path+"/complete", key+"-complete", strings.NewReader("{}"))
			if e != nil {
				return e
			}
		case "READY":
			r.Asset = j["Asset"].(string)
			return nil
		case "FAILED":
			if n != 0 {
				return fmt.Errorf("%v", j["Error"])
			}
			_, e = request("POST", path+"/retry", key+time.Now().String(), strings.NewReader("{}"))
			if e != nil {
				return e
			}
		default:
			time.Sleep(time.Second)
		}
	}
	return fmt.Errorf("仍在处理")
}
func main() {
	folder := flag.String("root", "", "source folder")
	manifest := flag.String("manifest", "", "JSONL manifest to upload")
	kind := flag.String("purpose", "card", "card/event/banner/portrait/badge")
	batch := flag.String("batch", "", "stable batch id")
	flag.Parse()
	if *folder == "" {
		flag.Usage()
		return
	}
	if *manifest == "" {
		if e := scan(*folder, *kind); e != nil {
			panic(e)
		}
		return
	}
	u, e := url.Parse(os.Getenv("YF_API"))
	if *batch == "" || e != nil || u.Scheme != "https" && u.Hostname() != "127.0.0.1" || os.Getenv("YF_TOKEN") == "" {
		panic("set batch, YF_API (https or loopback) and YF_TOKEN")
	}
	root, e := os.OpenRoot(*folder)
	if e != nil {
		panic(e)
	}
	defer root.Close()
	file, e := os.Open(*manifest)
	if e != nil {
		panic(e)
	}
	defer file.Close()
	s := bufio.NewScanner(file)
	out := json.NewEncoder(os.Stdout)
	for s.Scan() {
		var r Row
		if e = json.Unmarshal(s.Bytes(), &r); e != nil {
			panic(e)
		}
		if r.Asset == "" && r.Error == "" {
			if e = upload(root, &r, *batch); e != nil {
				r.Error = e.Error()
			}
		}
		if e = out.Encode(r); e != nil {
			panic(e)
		}
	}
	if s.Err() != nil {
		panic(s.Err())
	}
}
