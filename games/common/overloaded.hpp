#pragma once

// Lets std::visit take one lambda per type.
template <class... Fs>
struct Overloaded : Fs... { using Fs::operator()...; };
