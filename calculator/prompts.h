#pragma once

typedef struct { const char *label, *prompt; } Prompt;
typedef struct { const char *label; Prompt tools[9]; } PromptMenu;

/* Add another menu here to assign the next Shift+number shortcut. */
static const PromptMenu prompt_menus[] = {
    {"Algebra", {{"Solve", "Solve _ for x. Show the steps."},
        {"Factorise", "Factorise _."}, {"Expand", "Expand _."},
        {"Simplify", "Simplify _."}, {"Complete the square", "Complete the square for _."},
        {"Rearrange", "Rearrange _ to make _ the subject."}}},
    {"Calculus", {{"Differentiate", "Differentiate _ with respect to x."},
        {"Gradient", "Find the gradient of _ at x = _."},
        {"Integrate", "Find the indefinite integral of _ with respect to x."},
        {"Definite integral", "Integrate _ from x = _ to x = _."},
        {"Stationary points", "Find and classify the stationary points of _."}}},
    {"Probability", {{"Binomial probability", "Find P(X _) for X ~ Bin(_, _)."},
        {"Normal probability", "Find P(X _) for X ~ N(_, _), using variance."},
        {"Conditional probability", "Find P(_ given _) using _."},
        {"Combinations", "Calculate _ choose _ and explain."},
        {"Permutations", "Count ordered selections of _ from _ items."}}},
    {"Statistics", {{"Summary statistics", "Find mean, median and spread for _."},
        {"Interpret distribution", "Interpret this distribution: _."},
        {"Correlation", "Explain the correlation in _."},
        {"Hypothesis test", "Use _ to test _ at significance level _."}}},
    {"Trigonometry", {{"Solve trig equation", "Solve _ over the interval _."},
        {"Simplify identity", "Simplify this trig expression: _."},
        {"Sine rule", "Use the sine rule to find _ given _."},
        {"Cosine rule", "Use the cosine rule to find _ given _."}}},
    {"Sequences and Series", {{"Find nth term", "Find the nth term of _."},
        {"Arithmetic sum", "Sum the first _ terms with first term _ and difference _."},
        {"Geometric sum", "Sum the first _ terms with first term _ and ratio _."},
        {"Sum to infinity", "Find the sum to infinity with first term _ and ratio _."}}},
};
