#include <gtest/gtest.h>

#include <array>
#include <cstdio>
#include <string>
#include <sys/wait.h>

namespace {

// popen uses a shell; quote the generated executable path, including apostrophes.
std::string shell_quote(const std::string& value) {
  std::string result = "'";
  for (const char character : value) {
    result += character == '\'' ? "'\\''" : std::string(1, character);
  }
  return result + "'";
}

TEST(Cli, PrintsZikronAndExitsSuccessfully) {
  const auto command = shell_quote(ZIKRON_EXECUTABLE) + " 2>&1";
  FILE* process = popen(command.c_str(), "r");
  ASSERT_NE(process, nullptr);

  std::string output;
  std::array<char, 256> buffer{};
  while (const auto count = std::fread(buffer.data(), 1, buffer.size(), process)) {
    output.append(buffer.data(), count);
  }
  const bool read_failed = std::ferror(process) != 0;
  const int status = pclose(process);

  ASSERT_FALSE(read_failed);
  ASSERT_NE(status, -1);
  ASSERT_TRUE(WIFEXITED(status));
  EXPECT_EQ(WEXITSTATUS(status), 0);
  EXPECT_EQ(output, "Zikron\n");
}

} // namespace
