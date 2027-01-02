package main

import (
	"fmt"
	"strconv"
)

func main() {
	total := 0
	for i := 0; i < 3000000; i++ {
		label := "item " + strconv.Itoa(i) + ": " + strconv.Itoa(i*7)
		total += len(label)
	}
	fmt.Println(total)
}
