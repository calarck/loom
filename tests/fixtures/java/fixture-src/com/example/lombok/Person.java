package com.example.lombok;

import lombok.Data;

@Data
public class Person {
    private String name;
    private int age;

    public String describe() {
        return getName() + ":" + age;
    }
}
