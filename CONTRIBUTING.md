# Contributing

Thanks for your interest! This is a small learning project, so keep changes small and readable.

1. Fork the repo and create a branch.
2. Build and test before you push:
   ```sh
   make test
   make asan
   ```
3. Add a test for any new behaviour or bug fix (see `tests/`).
4. Follow the existing style: C11, no compiler warnings, comments that explain *why*.
5. Money is always integer paise in a `long long`, never `float` or `double`.
6. Open a pull request and describe what changed and why.
