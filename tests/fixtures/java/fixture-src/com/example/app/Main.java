package com.example.app;

import com.example.api.Greeter;
import com.example.impl.EnglishGreeter;

public class Main {
    public static void main(String[] args) {
        Greeter greeter = new EnglishGreeter();
        System.out.println(greeter.greet("world"));
    }
}
