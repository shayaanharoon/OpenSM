#include "opensm/isa/program.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string_view>
#include <variant>

namespace {

using opensm::isa::assemble;
using opensm::isa::Opcode;

TEST(Assembler, ResolvesForwardAndBackwardLabelsAndPreservesSourceLines) {
    const auto program = assemble("# comment\r\n"
                                  "begin:\tMOVI r31, 0XFFFFFFFF   # immediate\r\n"
                                  " BR p7, end\r\n"
                                  " BRA begin\r\n\r\n"
                                  "end: HALT");
    const auto instructions = program.instructions();
    ASSERT_EQ(instructions.size(), 4u);
    EXPECT_EQ(instructions[0].opcode, Opcode::movi);
    EXPECT_EQ(instructions[0].line, 2u);
    const auto immediate = std::get<opensm::isa::Immediate>(instructions[0].operands);
    EXPECT_EQ(immediate.destination, 31u);
    EXPECT_EQ(immediate.value, 0xffffffffu);
    const auto conditional = std::get<opensm::isa::ConditionalBranch>(instructions[1].operands);
    EXPECT_EQ(conditional.predicate, 7u);
    EXPECT_EQ(conditional.target, 3u);
    EXPECT_EQ(std::get<opensm::isa::Branch>(instructions[2].operands).target, 0u);
    EXPECT_EQ(instructions[3].line, 6u);
}

TEST(Assembler, DecodesAddressFormsAndSignedOffsetBounds) {
    const auto program = assemble("LOAD r0, [r1]\n"
                                  "LOAD r0, [ r1 + 2147483647 ]\n"
                                  "STORE [r31-2147483648], r0\n"
                                  "HALT\n");
    const auto instructions = program.instructions();
    EXPECT_EQ(std::get<opensm::isa::Memory>(instructions[0].operands).offset, 0);
    EXPECT_EQ(std::get<opensm::isa::Memory>(instructions[1].operands).offset, 2147483647);
    const auto store = std::get<opensm::isa::Memory>(instructions[2].operands);
    EXPECT_EQ(store.reg, 0u);
    EXPECT_EQ(store.base, 31u);
    EXPECT_EQ(store.offset, -2147483647 - 1);
}

TEST(Assembler, RejectsInvalidSyntaxAndOperands) {
    for (const auto source :
         {"# empty", "add r0, r1, r2", "MOV r0 r1", "MOV r0, r1,", "ADD r0,, r2", "HALT r0",
          "HALT,", "MOV r32, r1", "MOV p0, r1", "CMP p8, r0, r1", "MOVI r0, -1",
          "MOVI r0, 4294967296", "MOVI r0, 0x", "LOAD r0, r1", "LOAD r0, [r1 + 2147483648]",
          "STORE [r1 - 2147483649], r0", "STORE [r1 + -4], r0"}) {
        SCOPED_TRACE(source);
        EXPECT_THROW(static_cast<void>(assemble(source)), std::runtime_error);
    }
}

TEST(Assembler, RejectsInvalidDuplicateAndUnresolvedLabels) {
    for (const auto source : {"99: HALT", "dup: HALT\ndup: HALT", "BRA missing",
                              "BRA end\nHALT\nend:", "BRA End\nend: HALT", "BR p0, [x]"}) {
        SCOPED_TRACE(source);
        EXPECT_THROW(static_cast<void>(assemble(source)), std::runtime_error);
    }
}

TEST(Assembler, ReportsPhysicalLineForParseAndResolutionErrors) {
    for (const auto source : {"# comment\n\nBOGUS", "# comment\n\nBR p0, missing"}) {
        try {
            static_cast<void>(assemble(source));
            FAIL() << "Expected an assembly error";
        } catch (const std::runtime_error &error) {
            EXPECT_TRUE(std::string_view{error.what()}.starts_with("line 3: "));
        }
    }
}

} // namespace
