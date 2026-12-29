package main

import (
	"github.com/gin-gonic/gin"
	"image"
	"image/png"
	"os"
	"strings"
)

func serveImage(c *gin.Context, k string) {
	if assetPurposeFromKey(k) == "card" {
		fail(c, 404, "卡面仅在游戏客户端提供")
		return
	}
	serveUploadedImage(c, k, "private, no-store")
}

func serveUploadedImage(c *gin.Context, k, cacheControl string) {
	w := c.Query("w")
	switch w {
	case "180", "360", "720", "1440":
	default:
		w = "360"
	}
	if strings.HasSuffix(k, "-event") || strings.HasSuffix(k, "-banner") {
		if w == "180" || w == "360" {
			w = "640"
		} else {
			w = "1600"
		}
	} else if strings.HasSuffix(k, "-portrait") {
		w = "512"
	} else if strings.HasSuffix(k, "-badge") {
		w = "256"
	}
	c.Header("Cache-Control", cacheControl)
	path := "data/" + k + w + ".webp"
	if c.Query("format") != "png" {
		c.File(path)
		return
	}
	file, err := os.Open(path)
	if err != nil {
		fail(c, 404, "卡面文件缺失")
		return
	}
	defer file.Close()
	pic, _, err := image.Decode(file)
	if err != nil {
		fail(c, 422, "卡面无法解码")
		return
	}
	c.Header("Content-Type", "image/png")
	if err := png.Encode(c.Writer, pic); err != nil {
		_ = c.Error(err)
	}
}
