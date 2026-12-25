package transcode

import (
	"bytes"
	"crypto/rand"
	"crypto/sha256"
	"fmt"
	"github.com/gen2brain/webp"

	"golang.org/x/image/draw"
	_ "golang.org/x/image/webp"
	"image"
	_ "image/jpeg"
	_ "image/png"

	"os"
	"strconv"
)

type Variant struct {
	Width, Height, Bytes int
	Hash                 string
	Size                 int
}

func Process(b []byte, purpose string) (string, []Variant, error) {
	var variants []Variant
	cfg, format, err := image.DecodeConfig(bytes.NewReader(b))
	if format == "webp" && bytes.Contains(b, []byte("ANIM")) || format == "png" && bytes.Contains(b, []byte("acTL")) {
		return "", nil, fmt.Errorf("不支持动画")
	}
	if err != nil || len(b) > 16<<20 || cfg.Width > 8192 || cfg.Height > 8192 || cfg.Width*cfg.Height > 24000000 {
		return "", nil, fmt.Errorf("仅支持有效 PNG / JPEG / WebP，最大 16 MB、2400 万像素")
	}
	k := fmt.Sprintf("%x", sha256.Sum256(b))
	if purpose == "card" && cfg.Width < 900 {
		return "", nil, fmt.Errorf("竖卡至少 900×1200")
	}
	if purpose == "card" && cfg.Width*4 != cfg.Height*3 || (purpose == "event" || purpose == "banner") && cfg.Width*9 != cfg.Height*16 || (purpose == "portrait" || purpose == "badge") && cfg.Width != cfg.Height {
		return "", nil, fmt.Errorf("比例不符合用途，卡面 3:4、横幅封面 16:9、头像队徽 1:1")
	}
	widths := []int{180, 360, 720, 1440}
	switch purpose {
	case "event", "banner":
		widths = []int{640, 1600}
	case "portrait":
		widths = []int{512}
	case "badge":
		widths = []int{256}
	}
	src, _, err := image.Decode(bytes.NewReader(b))
	if err != nil {
		return "", nil, err
	}
	if err = immutable("data/"+k, b); err != nil {
		return "", nil, err
	}
	if purpose != "card" {
		k += "-" + purpose
	}
	for _, w := range widths {
		x := min(w, cfg.Width)
		y := max(1, x*cfg.Height/cfg.Width)
		path := "data/" + k + strconv.Itoa(w) + ".webp"
		if existing, e := os.ReadFile(path); e == nil {
			dimensions, format, err := image.DecodeConfig(bytes.NewReader(existing))
			if err != nil || format != "webp" || dimensions.Width != x || dimensions.Height != y {
				return "", nil, fmt.Errorf("%d 档校验失败", w)
			}
			variants = append(variants, Variant{x, y, len(existing), fmt.Sprintf("%x", sha256.Sum256(existing)), w})
			continue
		}
		dst := image.NewRGBA(image.Rect(0, 0, x, y))
		draw.CatmullRom.Scale(dst, dst.Bounds(), src, src.Bounds(), draw.Src, nil)
		var buf bytes.Buffer
		if err = webp.Encode(&buf, dst); err != nil {
			return "", nil, err
		}
		if err = immutable("data/"+k+strconv.Itoa(w)+".webp", buf.Bytes()); err != nil {
			return "", nil, err
		}
		variants = append(variants, Variant{x, y, buf.Len(), fmt.Sprintf("%x", sha256.Sum256(buf.Bytes())), w})
	}
	return k, variants, nil
}
func immutable(path string, data []byte) error {
	if old, e := os.ReadFile(path); e == nil {
		if bytes.Equal(old, data) {
			return nil
		}
		return fmt.Errorf("内容校验失败")
	}
	tmp := path + "." + rand.Text()
	if e := os.WriteFile(tmp, data, 0600); e != nil {
		return e
	}
	defer os.Remove(tmp)
	return os.Rename(tmp, path)
}
