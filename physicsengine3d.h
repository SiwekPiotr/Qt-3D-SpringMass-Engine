#ifndef PHYSICSENGINE3D_H
#define PHYSICSENGINE3D_H

#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QMatrix4x4>
#include <QVector3D>
#include <QQuaternion>
#include "springmasssystem3d.h"
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLBuffer>
#include <QVector4D>

class PhysicsEngine3D : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core
{
    Q_OBJECT

public:
    struct Vertex {
        QVector3D position;
        QVector3D normal;
    };

    struct LineVertex {
        QVector3D position;
        QVector4D color;
    };

    struct InstanceData {
        QVector3D position;
        QVector4D color;
    };

    explicit PhysicsEngine3D(QWidget *parent = nullptr);
    ~PhysicsEngine3D();

    void updateSimulation(float deltaTime);
    void createCubeGrid(int pointsPerSide, float spacing);
    void resetSystem();

    void createCloth(int widthPoints, int heightPoints, float spacing);

    void setSimulationMode(bool isCloth) { clothMode = isCloth; }

public slots:
    void setSpringStiffness(float stiffness);
    void setSpringDamping(float damping);
    void setSpringRestLength(float restLength);
    void setPointMass(float mass);
    void setPointsPerSide(int count);
    void setIntegrationMethod(IntegrationMethod method);
    void setSubsteps(int count);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void setupShaders();
    void setupSphereBuffers();
    void setupGroundBuffers();
    void setupSpringBuffers();
    void generateSphereGeometry(float radius, int slices, int stacks, std::vector<Vertex>& vertices, std::vector<GLuint>& indices);
    void generateGroundGeometry(std::vector<Vertex>& vertices, std::vector<LineVertex>& gridVertices);

    int findPointNearMouse(const QPoint& mousePos, float maxDistance = 20.0f);
    void handleCollisions();
    QVector3D screenToWorld(const QPoint& screenPos);
    QVector3D worldToScreen(const QVector3D& worldPos);
    QVector3D heldPosition;

    SpringMassSystem3D system;
    int selectedPoint = -1;
    float groundLevel;

    QMatrix4x4 projection;
    QMatrix4x4 view;
    QVector3D cameraTarget;
    QVector3D cameraUp;
    float cameraDistance;
    QPoint lastMousePos;
    QQuaternion cameraRotation;

    QVector3D mouseOffset;
    bool isDragging = false;
    bool isRotating = false;

    float currentStiffness;
    float currentDamping;
    float currentRestLength;
    float currentPointMass;
    int currentPointsPerSide;
    IntegrationMethod currentIntegrationMethod = IntegrationMethod::SymplecticEuler;
    int currentSubsteps = 1;

    void updateSpringParameters();

    bool clothMode = false;

    void createClothSprings(int widthPoints, int heightPoints, float spacing);

    std::vector<LineVertex> lineVertices;
    std::vector<InstanceData> instanceData;
    QOpenGLShaderProgram *shaderProgram = nullptr;

    QOpenGLVertexArrayObject sphereVAO;
    QOpenGLBuffer sphereVBO{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer sphereEBO{QOpenGLBuffer::IndexBuffer};
    QOpenGLBuffer sphereInstanceVBO{QOpenGLBuffer::VertexBuffer};
    int sphereIndexCount = 0;

    QOpenGLVertexArrayObject groundVAO;
    QOpenGLBuffer groundVBO{QOpenGLBuffer::VertexBuffer};
    int groundVertexCount = 0;

    QOpenGLVertexArrayObject groundGridVAO;
    QOpenGLBuffer groundGridVBO{QOpenGLBuffer::VertexBuffer};
    int groundGridVertexCount = 0;

    QOpenGLVertexArrayObject springsVAO;
    QOpenGLBuffer springsVBO{QOpenGLBuffer::VertexBuffer};
};

#endif
