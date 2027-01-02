package main

import (
	"encoding/json"
	"fmt"
	"strconv"
	"strings"
)

type Item struct {
	ID    int     `json:"id"`
	Name  string  `json:"name"`
	Price float64 `json:"price"`
}

func main() {
	var parts []string
	for i := 0; i < 50000; i++ {
		data, err := json.Marshal(Item{i, "item " + strconv.Itoa(i), float64(i) * 0.5})
		if err != nil {
			panic(err)
		}
		parts = append(parts, string(data))
	}
	var items []Item
	if err := json.Unmarshal([]byte("["+strings.Join(parts, ",")+"]"), &items); err != nil {
		panic(err)
	}
	total := 0
	for _, item := range items {
		total += item.ID
	}
	fmt.Println(total)
}
