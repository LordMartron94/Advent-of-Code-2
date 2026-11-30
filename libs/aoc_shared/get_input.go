package aocshared

import (
	"fmt"
	"os"
)

func GetInput(year, day int) string {
	content, err := os.ReadFile(inputPath("input.txt"))
	if err != nil {
		panic(err)
	}

	return string(content)
}

func GetTestInput(year, day int) string {
	content, err := os.ReadFile(inputPath("test_input.txt"))
	if err != nil {
		panic(err)
	}

	return string(content)
}

func GetTestInputN(year, day, n int) string {
	content, err := os.ReadFile(inputPath(fmt.Sprintf("test_input_%d.txt", n)))
	if err != nil {
		panic(err)
	}

	return string(content)
}

// The C runner selects one input explicitly; direct Go invocations keep their defaults.
func inputPath(fallback string) string {
	if selected := os.Getenv("AOC_INPUT_FILE"); selected != "" {
		return selected
	}
	return fallback
}
