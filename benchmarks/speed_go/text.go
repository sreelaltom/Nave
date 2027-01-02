package main

import (
	"fmt"
	"strconv"
	"strings"
)

func main() {
	var words []string
	for i := 0; i < 1000000; i++ {
		words = append(words, "w"+strconv.Itoa(i%1000))
	}
	total := 0
	for _, word := range strings.Split(strings.Join(words, " "), " ") {
		if word == "w7" || strings.HasSuffix(word, "99") {
			total += len(word)
		}
	}
	fmt.Println(total)
}
