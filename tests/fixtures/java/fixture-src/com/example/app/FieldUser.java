package com.example.app;

import com.example.api.Greeter;
import com.example.impl.EnglishGreeter;

public class FieldUser {
    private Greeter greeter = new EnglishGreeter();

    public String run() {
        return greeter.greet("world");
    }
}
