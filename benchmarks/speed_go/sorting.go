package main

import (
	"fmt"
	"slices"
)

func main() {
	x := 1
	var values []int
	for i := 0; i < 300000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		values = append(values, x)
	}
	slices.Sort(values)
	fmt.Println(values[0] + values[150000])
}
