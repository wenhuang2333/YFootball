FROM golang:1.27 AS build
WORKDIR /src
COPY go.mod go.sum ./
RUN go mod download
COPY cmd ./cmd
COPY internal ./internal
RUN CGO_ENABLED=0 go build -trimpath -o /server ./cmd/server
RUN CGO_ENABLED=0 go build -trimpath -o /transcoder ./cmd/transcoder
FROM debian:bookworm-slim
WORKDIR /app
RUN mkdir data && chown 65534:65534 data
COPY --from=build /server .
COPY --from=build /transcoder .
USER 65534
ENTRYPOINT ["/app/server"]
