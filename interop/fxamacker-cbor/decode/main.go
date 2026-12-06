// Reads lines "name hex" and prints "name <the value that fxamacker/cbor decoded, in the neutral form>" or
// "name error <text>".
package main

import (
	"bufio"
	"bytes"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"math"
	"math/big"
	"os"
	"strings"
	"time"

	"github.com/fxamacker/cbor/v2"
)

const nanosecondsOfASecond = 1_000_000_000

func secondsOf(t time.Time) string {
	seconds := big.NewRat(t.UnixNano(), nanosecondsOfASecond)
	if seconds.IsInt() {
		return seconds.Num().String()
	}
	return seconds.FloatString(9)
}

func neutral(value any) any {
	switch v := value.(type) {
	case nil, bool:
		return v
	case uint64:
		return map[string]any{"int": fmt.Sprint(v)}
	case int64:
		return map[string]any{"int": fmt.Sprint(v)}
	case float64:
		return map[string]any{"float": fmt.Sprintf("%016x", math.Float64bits(v))}
	case []byte:
		return map[string]any{"bstr": hex.EncodeToString(v)}
	case cbor.ByteString:
		return map[string]any{"bstr": hex.EncodeToString([]byte(v))}
	case string:
		return map[string]any{"tstr": v}
	case []any:
		items := make([]any, 0, len(v))
		for _, item := range v {
			items = append(items, neutral(item))
		}
		return map[string]any{"array": items}
	case map[any]any:
		pairs := make([]any, 0, len(v))
		for key, item := range v {
			pairs = append(pairs, []any{neutral(key), neutral(item)})
		}
		return map[string]any{"map": pairs}
	case cbor.Tag:
		return map[string]any{"tag": fmt.Sprint(v.Number), "value": neutral(v.Content)}
	case time.Time:
		return map[string]any{"time": secondsOf(v)}
	case cbor.SimpleValue:
		return map[string]any{"simple": uint8(v)}
	case big.Int:
		return map[string]any{"int": v.String()}
	case *big.Int:
		return map[string]any{"int": v.String()}
	}
	return map[string]any{"unknown": fmt.Sprintf("%T %v", value, value)}
}

func main() {
	lines := bufio.NewScanner(os.Stdin)
	for lines.Scan() {
		fields := strings.Fields(lines.Text())
		name := fields[0]
		item, err := hex.DecodeString(fields[1])
		var value any
		if err == nil {
			err = cbor.Unmarshal(item, &value)
		}
		if err != nil {
			fmt.Println(name, "error", err)
			continue
		}
		var text bytes.Buffer
		form := json.NewEncoder(&text)
		form.SetEscapeHTML(false)
		if err := form.Encode(neutral(value)); err != nil {
			fmt.Println(name, "error", err)
			continue
		}
		fmt.Println(name, strings.TrimSpace(text.String()))
	}
}
