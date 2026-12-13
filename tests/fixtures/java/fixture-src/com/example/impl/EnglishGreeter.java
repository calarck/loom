package com.example.impl;

import com.example.api.Greeter;

public class EnglishGreeter implements Greeter {
    private String prefix = "Hello";

    @Override
    public String greet(String name) {
        return prefix + ", " + name;
    }
}
