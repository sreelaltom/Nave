package main

import "fmt"

func main() {
	var numbers []int
	for i := 0; i < 5000000; i++ {
		numbers = append(numbers, i*3%1000003)
	}
	total := 0
	for _, number := range numbers {
		total += number
	}
	fmt.Println(total + numbers[4000000])
}
