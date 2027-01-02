package main

import (
	"fmt"
	"strconv"
)

func main() {
	counts := map[string]int{}
	x := 1
	for i := 0; i < 1000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		counts["w"+strconv.Itoa(x%50000)]++
	}
	fmt.Println(len(counts) + counts["w7"])
}
