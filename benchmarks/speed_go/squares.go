package main

import "fmt"

func main() {
	squares := map[int]int{}
	for i := 0; i < 1000000; i++ {
		squares[i*7] = i
	}
	total := 0
	for i := 0; i < 1000000; i++ {
		total += squares[i*7]
	}
	fmt.Println(total)
}
