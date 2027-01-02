package main

import "fmt"

type Sale struct {
	id    int
	price float64
	count int
}

func main() {
	var sales []Sale
	for i := 0; i < 1000000; i++ {
		sales = append(sales, Sale{i, float64(i) * 0.5, i % 7})
	}
	total := 0.0
	for _, sale := range sales {
		if sale.count > 2 {
			total += sale.price * float64(sale.count)
		}
	}
	fmt.Printf("%.1f\n", total)
}
