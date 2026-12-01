.PHONY: test

test:
	@build_dir=$$(mktemp -d) || exit 1; \
	trap 'rm -rf "$$build_dir"' EXIT; \
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Werror -pedantic \
		-Isrc src/ruler.c tests/test_ruler.c -o "$$build_dir/test_ruler" && "$$build_dir/test_ruler" && \
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Werror -pedantic \
		-Isrc src/calibration.c tests/test_calibration.c -o "$$build_dir/test_calibration" && \
		"$$build_dir/test_calibration"
