// Redis is an accelerator. Authoritative revisions and receipts live in the database.
package coord

import (
	"context"
	"crypto/rand"
	"github.com/redis/go-redis/v9"
	"os"
	"time"
)

var Client *redis.Client
var ctx = context.Background()

func Init() {
	addr := os.Getenv("REDIS_URL")
	if addr == "" {
		return
	}
	opts, err := redis.ParseURL(addr)
	if err != nil {
		panic("invalid REDIS_URL")
	}
	opts.DialTimeout = 250 * time.Millisecond
	opts.ReadTimeout = 400 * time.Millisecond
	opts.WriteTimeout = 400 * time.Millisecond
	opts.MaxRetries = -1
	Client = redis.NewClient(opts)
}
func key(k string) string { return "yf:" + os.Getenv("REDIS_NAMESPACE") + ":" + k }
func Lease(name string, ttl time.Duration) (func(), bool) {
	noop := func() {}
	if Client == nil {
		return noop, true
	}
	token := rand.Text()
	k := key("lease:" + name)
	ok, err := Client.SetNX(ctx, k, token, ttl).Result()
	if err != nil {
		return noop, true
	}
	if !ok {
		return noop, false
	}
	return func() {
		Client.Eval(ctx, "if redis.call('get',KEYS[1])==ARGV[1] then return redis.call('del',KEYS[1]) end return 0", []string{k}, token)
	}, true
}
func Limited(ip string) bool {
	if Client == nil {
		return false
	}
	n, e := Client.Eval(ctx, "local n=redis.call('incr',KEYS[1]); if n==1 then redis.call('expire',KEYS[1],60) end; return n", []string{key("limit:" + ip)}).Int()
	return e == nil && n > 10
}
func Put(k, v string, ttl time.Duration) {
	if Client != nil {
		Client.Set(ctx, key(k), v, ttl)
	}
}
func Get(k string) string {
	if Client == nil {
		return ""
	}
	s, _ := Client.Get(ctx, key(k)).Result()
	return s
}
func Notify(topic, msg string) {
	if Client != nil {
		Client.Publish(ctx, key(topic), msg)
	}
}
func Wake(ctx context.Context, topic string) <-chan struct{} {
	out := make(chan struct{}, 1)
	if Client != nil {
		go func() {
			p := Client.Subscribe(ctx, key(topic))
			defer p.Close()
			ch := p.Channel()
			for {
				select {
				case <-ctx.Done():
					return
				case _, ok := <-ch:
					if !ok {
						return
					}
					select {
					case out <- struct{}{}:
					default:
					}
				}
			}
		}()
	}
	return out
}

// The publisher may restart after XADD and before saving its acknowledgement.
// A short-lived event ID prevents duplicate appends during recovery.
func Emit(eventID, body string) bool {
	if Client == nil {
		return false
	}
	_, err := Client.Eval(ctx, `if redis.call('exists',KEYS[2])==1 then return 0 end
 redis.call('xadd',KEYS[1],'MAXLEN','~','10000','*','event',ARGV[1])
 redis.call('set',KEYS[2],'1','EX',86400)
 return 1`, []string{key("{catalog}:stream"), key("{catalog}:seen:" + eventID)}, body).Result()
	return err == nil
}
func Status() string {
	if Client == nil {
		return "未配置"
	}
	if Client.Ping(ctx).Err() != nil {
		return "降级运行"
	}
	return "已连接"
}
