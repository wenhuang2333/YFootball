package main

import (
	"github.com/gin-gonic/gin"
	"strings"
)

func serveImage(c *gin.Context, k string) {
	if lc, ok := lookupLocalCard(k); ok {
		serveLocalCard(c, lc, "private, max-age=3600")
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
	c.File("data/" + k + w + ".webp")
}
