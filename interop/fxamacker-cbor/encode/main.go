// Writes each case of direction "read" with fxamacker/cbor: "name hex", or "name cannot <reason>".
package main

import (
	"bytes"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"math/big"
	"os"
	"reflect"
	"strconv"

	"github.com/fxamacker/cbor/v2"
	"github.com/x448/float16"
)

const simpleValueUndefined = cbor.SimpleValue(23)

type cannot struct{ reason string }

func (c cannot) Error() string { return c.reason }

type testCase struct {
	Name      string
	Direction string
	Value     any
}

func kindOf(value map[string]any) (string, any) {
	for kind, content := range value {
		if kind != "value" {
			return kind, content
		}
	}
	return "", nil
}

func integer(text string) (any, error) {
	if unsigned, err := strconv.ParseUint(text, 10, 64); err == nil {
		return unsigned, nil
	}
	if signed, err := strconv.ParseInt(text, 10, 64); err == nil {
		return signed, nil
	}
	if large, ok := new(big.Int).SetString(text, 10); ok {
		return *large, nil
	}
	return nil, cannot{"no integer in " + text}
}

func nativePair(pair any) (any, any, error) {
	key, err := native(pair.([]any)[0])
	if err != nil {
		return nil, nil, err
	}
	if text, isBytes := key.([]byte); isBytes {
		key = cbor.ByteString(text)
	} else if key != nil && !reflect.TypeOf(key).Comparable() {
		return nil, nil, cannot{"a Go map takes no key of the type " + reflect.TypeOf(key).String()}
	}
	item, err := native(pair.([]any)[1])
	return key, item, err
}

func aKeyStandsTwice(pairs []any) bool {
	texts := map[string]bool{}
	for _, pair := range pairs {
		text, _ := json.Marshal(pair.([]any)[0])
		texts[string(text)] = true
	}
	return len(texts) != len(pairs)
}

// A Go map holds each key once. The streaming encoder writes the pairs one by one into a map of indefinite length.
func writeThePairsOneByOne(item *bytes.Buffer, pairs []any) error {
	stream := cbor.NewEncoder(item)
	if err := stream.StartIndefiniteMap(); err != nil {
		return err
	}
	for _, pair := range pairs {
		key, content, err := nativePair(pair)
		if err != nil {
			return err
		}
		if err := stream.Encode(key); err != nil {
			return err
		}
		if err := stream.Encode(content); err != nil {
			return err
		}
	}
	return stream.EndIndefinite()
}

// Go has no half float. The package float16 gives the value of the bits, and the option ShortestFloat16 writes it
// as a half float again.
func writeAHalfFloat(item *bytes.Buffer, bits string) error {
	half, err := strconv.ParseUint(bits, 16, 16)
	if err != nil {
		return err
	}
	mode, err := cbor.EncOptions{ShortestFloat: cbor.ShortestFloat16}.EncMode()
	if err != nil {
		return err
	}
	return mode.NewEncoder(item).Encode(float16.Frombits(uint16(half)).Float32())
}

func write(item *bytes.Buffer, value any) error {
	if object, isObject := value.(map[string]any); isObject {
		kind, content := kindOf(object)
		if kind == "float16" {
			return writeAHalfFloat(item, content.(string))
		}
		if kind == "map" && aKeyStandsTwice(content.([]any)) {
			return writeThePairsOneByOne(item, content.([]any))
		}
	}
	made, err := native(value)
	if err != nil {
		return err
	}
	return cbor.NewEncoder(item).Encode(made)
}

func native(value any) (any, error) {
	object, isObject := value.(map[string]any)
	if !isObject {
		return value, nil
	}
	kind, content := kindOf(object)
	switch kind {
	case "int":
		return integer(content.(string))
	case "float16", "float32", "float64":
		bits, err := hex.DecodeString(content.(string))
		if err != nil {
			return nil, err
		}
		switch kind {
		case "float16":
			return nil, cannot{"Go has no half float, and the driver writes one only as a whole item"}
		case "float32":
			return math.Float32frombits(binary.BigEndian.Uint32(bits)), nil
		}
		return math.Float64frombits(binary.BigEndian.Uint64(bits)), nil
	case "bstr":
		return hex.DecodeString(content.(string))
	case "tstr":
		return content, nil
	case "array":
		items := []any{}
		for _, item := range content.([]any) {
			made, err := native(item)
			if err != nil {
				return nil, err
			}
			items = append(items, made)
		}
		return items, nil
	case "map":
		pairs := map[any]any{}
		for _, pair := range content.([]any) {
			key, item, err := nativePair(pair)
			if err != nil {
				return nil, err
			}
			pairs[key] = item
		}
		if len(pairs) != len(content.([]any)) {
			return nil, cannot{"a Go map holds each key once, and the driver writes a key twice only in a map that is a whole item"}
		}
		return pairs, nil
	case "tag":
		number, err := strconv.ParseUint(content.(string), 10, 64)
		if err != nil {
			return nil, err
		}
		inside, err := native(object["value"])
		if err != nil {
			return nil, err
		}
		return cbor.Tag{Number: number, Content: inside}, nil
	case "undefined":
		return simpleValueUndefined, nil
	case "simple":
		return cbor.SimpleValue(content.(float64)), nil
	}
	return nil, cannot{"no form for " + kind}
}

func main() {
	text, err := os.ReadFile(os.Args[1])
	if err != nil {
		panic(err)
	}
	var file struct{ Cases []testCase }
	if err := json.Unmarshal(text, &file); err != nil {
		panic(err)
	}
	for _, c := range file.Cases {
		if c.Direction != "read" {
			continue
		}
		var item bytes.Buffer
		err := write(&item, c.Value)
		var reason cannot
		if errors.As(err, &reason) {
			fmt.Println(c.Name, "cannot", reason)
		} else if err != nil {
			fmt.Println(c.Name, "cannot", err)
		} else {
			fmt.Println(c.Name, hex.EncodeToString(item.Bytes()))
		}
	}
}
