package main

import (
	"context"
	"log"
	"os"
	"os/signal"
	"syscall"
	"yfootball/internal/coord"
	"yfootball/internal/transcode"
)

func main() {
	ctx, cancel := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer cancel()
	coord.Init()
	if err := transcode.Run(ctx); err != nil {
		log.Fatal(err)
	}
}
