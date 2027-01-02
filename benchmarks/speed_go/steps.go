package main

import "fmt"

func longest(limit int) int {
	best := 0
	for start := 1; start < limit; start++ {
		n, steps := start, 0
		for n != 1 {
			if n%2 == 0 {
				n /= 2
			} else {
				n = n*3 + 1
			}
			steps++
		}
		if steps > best {
			best = steps
		}
	}
	return best
}

func main() {
	fmt.Println(longest(300000))
}
