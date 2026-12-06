// The driver of fxamacker/cbor (Go) in the bench across languages: decode into a struct with typed members, each
// text an owned string, and encode of that struct. Each output is a new slice, as cbor.Marshal gives it.
// usage: driver <message file> <warm-up milliseconds>
package main

import (
	"bytes"
	"fmt"
	"os"
	"runtime"
	"strconv"
	"time"

	"github.com/fxamacker/cbor/v2"
)

type address struct {
	X0 uint8 `cbor:"x0"`
	X1 uint8 `cbor:"x1"`
	X2 uint8 `cbor:"x2"`
	X3 uint8 `cbor:"x3"`
}

type logLine struct {
	Address  address `cbor:"address"`
	Identity string  `cbor:"identity"`
	Userid   string  `cbor:"userid"`
	Date     string  `cbor:"date"`
	Request  string  `cbor:"request"`
	Code     uint16  `cbor:"code"`
	Size     uint64  `cbor:"size"`
}

type logLines struct {
	Logs []logLine `cbor:"logs"`
}

const countOfSamples = 7
const timeOfASample = 50 * time.Millisecond

func printTheSamples(row string, warmUp time.Duration, records int, onePass func()) {
	for start := time.Now(); time.Since(start) < warmUp; {
		onePass()
	}
	for sample := 0; sample < countOfSamples; sample++ {
		passes := 0
		start := time.Now()
		elapsed := time.Duration(0)
		for elapsed < timeOfASample {
			onePass()
			passes++
			elapsed = time.Since(start)
		}
		fmt.Printf("%s %.2f\n", row, float64(elapsed.Nanoseconds())/float64(passes)/float64(records))
	}
}

func must(err error) {
	if err != nil {
		fmt.Println("check FAILED", err)
		os.Exit(1)
	}
}

func main() {
	message, err := os.ReadFile(os.Args[1])
	must(err)
	milliseconds, err := strconv.Atoi(os.Args[2])
	must(err)
	warmUp := time.Duration(milliseconds) * time.Millisecond

	var value logLines
	must(cbor.Unmarshal(message, &value))
	written, err := cbor.Marshal(value)
	must(err)
	sumOfSizes := uint64(0)
	bytesOfText := 0
	for _, line := range value.Logs {
		sumOfSizes += line.Size
		bytesOfText += len(line.Identity) + len(line.Userid) + len(line.Date) + len(line.Request)
	}
	equal := "no"
	if bytes.Equal(written, message) {
		equal = "yes"
	}
	fmt.Printf("check records %d sum_of_sizes %d bytes_of_text %d encoded_bytes %d encode_equals_the_message %s\n",
		len(value.Logs), sumOfSizes, bytesOfText, len(written), equal)

	printTheSamples("decode", warmUp, len(value.Logs), func() {
		var decoded logLines
		must(cbor.Unmarshal(message, &decoded))
		runtime.KeepAlive(decoded)
	})
	printTheSamples("encode", warmUp, len(value.Logs), func() {
		encoded, err := cbor.Marshal(value)
		must(err)
		runtime.KeepAlive(encoded)
	})
}
