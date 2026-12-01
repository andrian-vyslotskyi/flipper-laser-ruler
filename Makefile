.PHONY: test

test:
	@build_dir=$$(mktemp -d) || exit 1; \
	trap 'rm -rf "$$build_dir"' EXIT; \
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Werror -pedantic \
		-I. src/measurement/ruler.c tests/test_ruler.c -o "$$build_dir/test_ruler" && \
		"$$build_dir/test_ruler" && \
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Werror -pedantic \
		-I. src/measurement/calibration.c tests/test_calibration.c -o "$$build_dir/test_calibration" && \
		"$$build_dir/test_calibration" && \
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Werror -pedantic \
		-I. src/measurement/precision.c tests/test_precision.c -o "$$build_dir/test_precision" && \
		"$$build_dir/test_precision"
