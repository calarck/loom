package com.example.spring;

import org.springframework.stereotype.Service;

@Service
public class UserServiceImpl implements UserService {
    @Override
    public String find() {
        return "user";
    }
}
