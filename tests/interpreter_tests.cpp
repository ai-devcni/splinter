#include "interpreter.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void testExpressions() {
    // Operator precedence and integer arithmetic are checked together with printed output.
    std::ostringstream output;
    splinter::execute("print(2 + 3 * 4)\nprint((10 - 4) // 3)\nprint(2 ** 8)\n", output);
    require(output.str() == "14\n2\n256\n", "expression evaluation produced unexpected output");
}

void testExpressionEdgeCases() {
    // Unary operators, Boolean values and list indexing should compose correctly.
    std::ostringstream output;
    splinter::execute(
        "print(-3 * -2)\n"
        "print(not False)\n"
        "print([10, 20, 30][2])\n",
        output);
    require(output.str() == "6\n1\n30\n", "expression edge cases produced unexpected output");
}

void testListsLoopsAndFunctions() {
    // This case connects list indexing, range iteration, and function calls in one programme.
    std::ostringstream output;
    std::string source =
        "numbers = [1, 2, 3]\n"
        "print(len(numbers))\n"
        "print(numbers[1])\n"
        "total = 0\n"
        "for number in range(1, 5):\n"
        "    total = total + number\n"
        "print(total)\n"
        "\n"
        "def square(value):\n"
        "    return value * value\n"
        "\n"
        "print(square(6))\n";
    splinter::execute(source, output);
    require(output.str() == "3\n2\n10\n36\n", "lists, loops or functions produced unexpected output");
}

void testConditionals() {
    // The first matching branch is executed, including an elif chain.
    std::ostringstream output;
    splinter::execute(
        "count = 3\n"
        "if count < 3:\n"
        "    print('small')\n"
        "elif count == 3:\n"
        "    print('exact')\n"
        "else:\n"
        "    print('large')\n",
        output);
    require(output.str() == "exact\n", "conditionals produced unexpected output");
}

void testControlFlowAndStrings() {
    // Strings, while loops, break and continue should work together predictably.
    std::ostringstream output;
    splinter::execute(
        "count = 0\n"
        "while count < 5:\n"
        "    count = count + 1\n"
        "    if count == 2:\n"
        "        continue\n"
        "    if count == 4:\n"
        "        break\n"
        "    print('count', count)\n",
        output);
    require(output.str() == "count 1\ncount 3\n", "control flow or strings produced unexpected output");
}

void testShortCircuitAndComposition() {
    // Boolean operators should compose without evaluating an unnecessary right-hand expression.
    std::ostringstream output;
    splinter::execute(
        "print(False and missing_name)\n"
        "print(True or missing_name)\n"
        "print('spl' + 'inter')\n"
        "print([1, 2] + [3, 4])\n",
        output);
    require(output.str() == "0\n1\nsplinter\n[1, 2, 3, 4]\n",
        "short-circuit or composition operations produced unexpected output");
}

void testFunctionReturnsAndScope() {
    // Parameters should shadow outer names, whilst the outer environment remains unchanged.
    std::ostringstream output;
    splinter::execute(
        "value = 10\n"
        "def identity(value):\n"
        "    return value\n"
        "print(identity(3))\n"
        "print(value)\n",
        output);
    require(output.str() == "3\n10\n",
        "function returns or lexical scope produced unexpected output");
}

void testNestedFunctionsAndClosures() {
    // Nested functions should retain the enclosing environment when invoked.
    std::ostringstream output;
    splinter::execute(
        "base = 5\n"
        "def make_adder(amount):\n"
        "    def add(value):\n"
        "        return value + amount\n"
        "    return add\n"
        "\n"
        "add_five = make_adder(base)\n"
        "print(add_five(7))\n",
        output);
    require(output.str() == "12\n",
        "nested functions or closures produced unexpected output");
}

void testListSubscriptAssignment() {
    // Subscript assignment should update existing list elements in place.
    std::ostringstream output;
    splinter::execute(
        "numbers = [10, 20, 30]\n"
        "numbers[1] = 25\n"
        "print(numbers)\n"
        "print(numbers[1])\n",
        output);
    require(output.str() == "[10, 25, 30]\n25\n",
        "list subscript assignment produced unexpected output");
}

void testNegativeListSubscriptAssignment() {
    // Negative subscript assignment should address elements from the end of a list.
    std::ostringstream output;
    splinter::execute(
        "numbers = [10, 20, 30]\n"
        "numbers[-1] = 35\n"
        "print(numbers)\n",
        output);
    require(output.str() == "[10, 20, 35]\n",
        "negative list subscript assignment produced unexpected output");
}

void testInvalidListSubscriptAssignment() {
    // Assignments beyond the list bounds should produce the same explicit range error as reads.
    try {
        std::ostringstream output;
        splinter::execute("numbers = [10, 20]\nnumbers[3] = 30\n", output);
        throw std::runtime_error("out-of-range list assignment was accepted");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "list index out of range",
            "out-of-range list assignment produced an unexpected error");
    }
}

void testRangeValidation() {
    try {
        std::ostringstream output;
        splinter::execute("print(range('three'))\n", output);
        throw std::runtime_error("non-numeric range argument was accepted");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "range() expects integer arguments",
            "non-numeric range argument produced an unexpected error");
    }

    try {
        std::ostringstream output;
        splinter::execute("print(range(1, 5, 0))\n", output);
        throw std::runtime_error("zero range step was accepted");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "range() step cannot be zero",
            "zero range step produced an unexpected error");
    }
}

void testFunctionArgumentValidation() {
    try {
        std::ostringstream output;
        splinter::execute(
            "def add(left, right):\n"
            "    return left + right\n"
            "print(add(1))\n",
            output);
        throw std::runtime_error("missing function argument was accepted");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "expected 2 arguments",
            "missing function argument produced an unexpected error");
    }

    std::ostringstream output;
    splinter::execute(
        "def no_value():\n"
        "    pass\n"
        "print(no_value())\n",
        output);
    require(output.str() == "None\n",
        "implicit function return produced unexpected output");
}

void testArithmeticDivisionErrors() {
    std::ostringstream output;
    splinter::execute(
        "print(7 // 2)\n"
        "print(7 % 4)\n",
        output);
    require(output.str() == "3\n3\n",
        "floor division or modulo produced unexpected output");

    try {
        std::ostringstream output;
        splinter::execute("print(10 / 0)\n", output);
        throw std::runtime_error("division by zero was accepted");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "division by zero",
            "division by zero produced an unexpected error");
    }

    try {
        std::ostringstream output;
        splinter::execute("print(7 % 0)\n", output);
        throw std::runtime_error("modulo by zero was accepted");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "division by zero",
            "modulo by zero produced an unexpected error");
    }

    try {
        std::ostringstream output;
        splinter::execute("print(+'text')\n", output);
        throw std::runtime_error("unary plus was accepted for a string");
    } catch (const splinter::InterpreterError& error) {
        require(std::string(error.what()) == "unary '+' requires a number",
            "unary plus produced an unexpected error");
    }
}

void testComparisonAndEquality() {
    std::ostringstream output;
    splinter::execute(
        "print(3 < 4)\n"
        "print(5 >= 5)\n"
        "print([1, 2] == [1, 2])\n"
        "print([1, 2] != [1, 3])\n",
        output);
    require(output.str() == "1\n1\n1\n1\n",
        "comparison or equality produced unexpected output");
}

void testTruthiness() {
    std::ostringstream output;
    splinter::execute(
        "print(not '')\n"
        "print(not 'text')\n"
        "print(not [])\n"
        "print(not [0])\n",
        output);
    require(output.str() == "1\n0\n1\n0\n",
        "string or list truthiness produced unexpected output");
}

} // namespace

int main() {
    try {
        std::cout << "Running interpreter tests...\n";
        testExpressions();
        testExpressionEdgeCases();
        testListsLoopsAndFunctions();
        testConditionals();
        testControlFlowAndStrings();
        testShortCircuitAndComposition();
        testFunctionReturnsAndScope();
        testNestedFunctionsAndClosures();
        testListSubscriptAssignment();
        testNegativeListSubscriptAssignment();
        testInvalidListSubscriptAssignment();
        testRangeValidation();
        testFunctionArgumentValidation();
        testArithmeticDivisionErrors();
        testComparisonAndEquality();
        testTruthiness();
        std::cout << "All interpreter tests passed.\n";
    } catch (const std::exception& error) {
        std::cerr << "Interpreter test failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
