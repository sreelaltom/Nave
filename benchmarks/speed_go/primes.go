package main

import "fmt"

func isPrime(n int) bool {
	for divisor := 2; divisor*divisor <= n; divisor++ {
		if n%divisor == 0 {
			return false
		}
	}
	return true
}

func main() {
	count := 0
	for n := 2; n < 300000; n++ {
		if isPrime(n) {
			count++
		}
	}
	fmt.Println(count)
}
