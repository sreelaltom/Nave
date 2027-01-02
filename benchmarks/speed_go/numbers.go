package main

import "fmt"

func main() {
	x, total := 1, 0
	for i := 0; i < 10000000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		if x%3 == 0 {
			total += i
		}
	}
	fmt.Println(total)
}
