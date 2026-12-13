package com.example.spring;

import org.springframework.beans.factory.annotation.Autowired;

public class UserController {
    @Autowired
    private UserService userService;

    public void handle() {
        userService.find();
    }
}
